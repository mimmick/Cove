package tv.cove.browser;

import tv.cove.input.Popup;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.pm.*;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import android.widget.ProgressBar;
import java.io.*;
import java.util.Arrays;
import java.util.concurrent.*;

/** Manual checks only. No work is scheduled by opening a site or playing video. */
final class PlayerUpdater {
    private static final int SETTINGS=741;
    // Serialize cache writes even across activity recreation.
    private static final ExecutorService IO=new ThreadPoolExecutor(0,1,20L,TimeUnit.SECONDS,
        new LinkedBlockingQueue<Runnable>());
    private final BrowserActivity a;
    private final PlayerTransfer.Cache cache=new PlayerTransfer.Cache();
    private final File dir;
    private final String installed;
    private PlayerTransfer job;
    private AlertDialog dialog;
    private PlayerRelease waiting;
    private boolean resumed;
    private Runnable deferred;

    PlayerUpdater(BrowserActivity activity){
        a=activity;
        dir=new File(a.getCacheDir(),"player-installer");
        try{installed=a.getPackageManager().getPackageInfo(a.getPackageName(),0).versionName;}
        catch(PackageManager.NameNotFoundException impossible){throw new IllegalStateException(impossible);}
        // Discard a completed upgrade without touching a newer pending installer.
        IO.execute(()->{
            new File(dir,"CovePlayer-"+installed+".apk").delete();
            new File(dir,"transfer.part.apk").delete();
        });
    }
    void resume(){
        resumed=true;
        if(deferred!=null){Runnable r=deferred;deferred=null;r.run();}
    }
    void pause(){resumed=false;}
    void close(){
        resumed=false;waiting=null;cancel();
        if(dialog!=null)dialog.dismiss();
    }
    private void cancel(){
        if(job!=null)job.cancel();
        job=null;deferred=null;
    }
    private AlertDialog.Builder box(String title,String message){
        return new AlertDialog.Builder(a).setTitle(title).setMessage(message);
    }
    private void info(String title,String message){
        dialog=Popup.inputs(box(title,message).setPositiveButton("Close",null).show());
    }
    private void deliver(PlayerTransfer task,Runnable action){
        a.runOnUiThread(()->{
            if(task!=job||a.isFinishing()||a.isDestroyed())return;
            if(!resumed){deferred=()->deliver(task,action);return;}
            job=null;
            if(dialog!=null)dialog.dismiss();
            action.run();
        });
    }
    private void failure(PlayerTransfer task,Exception e){
        String why=e instanceof java.net.UnknownHostException||e instanceof java.net.ConnectException?
            "Could not reach GitHub. Check your connection and try again.":
            e instanceof java.net.SocketTimeoutException?"GitHub took too long to respond. Try again later.":
            e instanceof IOException&&e.getMessage()!=null&&e.getMessage().length()<140?
            e.getMessage():"Could not verify the browser update. Try again later.";
        deliver(task,()->dialog=Popup.inputs(box("Browser update unavailable",why)
            .setPositiveButton("Check again",(d,i)->check()).setNegativeButton("Close",null).show()));
    }
    private PlayerTransfer begin(String title,String text,ProgressBar bar){
        PlayerTransfer task=new PlayerTransfer();job=task;
        AlertDialog.Builder builder=box(title,text)
            .setNegativeButton("Cancel",(d,i)->cancel()).setOnCancelListener(d->cancel());
        if(bar!=null)builder.setView(bar);
        dialog=Popup.inputs(builder.show());
        return task;
    }
    void check(){
        if(job!=null||waiting!=null||a.full)return;
        if(!PlayerRelease.APP.equals(a.getPackageName())){
            info("Browser updates","These updates are for Cove Player Browser.");return;
        }
        PlayerTransfer task=begin("Checking for browser updates","Installed version "+installed+"\nChecking public releases on GitHub…",null);
        IO.execute(()->{
            try{
                String abi=PlayerRelease.abi(android.os.Process.is64Bit(),Build.SUPPORTED_ABIS);
                PlayerRelease r=task.check(installed,abi,beta(),cache);
                deliver(task,()->{
                    if(r==null)dialog=Popup.inputs(box("Browser is up to date","Cove Player Browser "+installed+" is installed.\nReleases: "+(beta()?"Beta":"Stable"))
                        .setPositiveButton("Close",null).setNeutralButton("Stable or beta",(d,i)->channel()).show());
                    else prompt(r);
                });
            }catch(Exception e){failure(task,e);}
        });
    }
    private boolean beta(){return a.getPreferences(0).getBoolean("beta",false);}
    private void channel(){
        String[] rows={"Stable  ·  Finished releases","Beta  ·  Pre-releases too, as soon as they are out"};
        dialog=Popup.inputs(new AlertDialog.Builder(a).setTitle("Browser releases").setSingleChoiceItems(rows,beta()?1:0,(d,i)->{
            d.dismiss();a.getPreferences(0).edit().putBoolean("beta",i==1).apply();check();
        }).setNegativeButton("Close",null).show());
    }
    private void prompt(PlayerRelease r){
        long mb=(r.size+1048575L)/1048576L;
        dialog=Popup.inputs(box("Browser "+r.version+" is available",
            "Installed version "+installed+"\nDownload "+mb+" MB from "+PlayerRelease.REPO+" on GitHub? Android will ask you to confirm installation.")
            .setNeutralButton("Stable or beta",(d,i)->channel()).setNegativeButton("Later",null).setPositiveButton("Download",(d,i)->allow(r)).show());
    }
    private void allow(PlayerRelease r){
        if(a.getPackageManager().canRequestPackageInstalls()){download(r);return;}
        dialog=Popup.inputs(box("Allow browser updates","Select Cove Player Browser on the next screen, allow installs, then press Back to continue.")
            .setNegativeButton("Cancel",null).setPositiveButton("Open settings",(d,i)->{
                try{
                    waiting=r;
                    a.startActivityForResult(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                        Uri.parse("package:"+a.getPackageName())),SETTINGS);
                }catch(RuntimeException ex){
                    waiting=null;
                    info("Open Google TV settings","Under Install unknown apps, allow Cove Player Browser. Then select Updates again.");
                }
            }).show());
    }
    boolean permissionResult(int request){
        if(request!=SETTINGS)return false;
        PlayerRelease r=waiting;waiting=null;
        if(r!=null){
            if(a.getPackageManager().canRequestPackageInstalls())download(r);
            else info("Update canceled","The browser needs permission to open the Android installer. Nothing was downloaded.");
        }
        return true;
    }
    private void download(PlayerRelease r){
        ProgressBar progress=new ProgressBar(a,null,android.R.attr.progressBarStyleHorizontal);
        progress.setMax(100);progress.setPadding(a.dp(24),a.dp(10),a.dp(24),a.dp(10));
        PlayerTransfer task=begin("Updating browser to "+r.version,"Preparing download…",progress);
        IO.execute(()->{
            File part=new File(dir,"transfer.part.apk"),file=new File(dir,"CovePlayer-"+r.version+".apk");
            try{
                if(!dir.isDirectory()&&!dir.mkdirs())throw new IOException("Cannot open update storage.");
                // Keep only one complete installer. A canceled system prompt can reuse it.
                File[] files=dir.listFiles();
                if(files!=null)for(File old:files)if(!old.equals(file))old.delete();
                if(file.exists()){
                    try(FileInputStream in=new FileInputStream(file)){task.verifyCopy(r,in,null,null);}
                    catch(InterruptedIOException ex){throw ex;}
                    catch(IOException invalid){if(!file.delete())throw invalid;}
                }
                File toVerify=file;
                if(!file.exists()){
                    if(dir.getUsableSpace()<r.size+16*1024*1024L)throw new IOException("Free up storage on the TV before updating.");
                    task.download(r,part,n->a.runOnUiThread(()->{
                        if(task!=job)return;
                        progress.setProgress(n);
                        dialog.setMessage(n<100?"Downloading from GitHub · "+n+"%":"Verifying the APK…");
                    }));
                    toVerify=part;
                }
                verify(toVerify,r);
                if(toVerify==part&&!part.renameTo(file))throw new IOException("Could not save the installer.");
                deliver(task,()->install(file));
            }catch(Exception e){failure(task,e);}
            finally{part.delete();}
        });
    }
    @SuppressWarnings("deprecation")
    private void verify(File file,PlayerRelease r)throws Exception{
        PackageManager pm=a.getPackageManager();
        int flags=Build.VERSION.SDK_INT>=28?PackageManager.GET_SIGNING_CERTIFICATES:PackageManager.GET_SIGNATURES;
        PackageInfo current=pm.getPackageInfo(a.getPackageName(),flags),next=pm.getPackageArchiveInfo(file.getPath(),flags);
        if(next==null)throw new IOException("Android could not read the downloaded APK.");
        Signature[] here=signers(current),there=signers(next);
        r.checkArchive(file,next.packageName,next.versionName,code(current),code(next),
            here!=null&&here.length>0&&Arrays.equals(here,there));
    }
    @SuppressWarnings("deprecation")
    private static Signature[] signers(PackageInfo i){
        if(Build.VERSION.SDK_INT>=28)return i.signingInfo==null?null:i.signingInfo.getApkContentsSigners();
        return i.signatures;
    }
    @SuppressWarnings("deprecation")
    private static long code(PackageInfo i){return Build.VERSION.SDK_INT>=28?i.getLongVersionCode():i.versionCode;}
    private void install(File file){
        try{
            Uri uri=InstallerProvider.getUriForFile(a,a.getPackageName()+".installer",file);
            Intent open=new Intent(Intent.ACTION_VIEW).setDataAndType(uri,"application/vnd.android.package-archive")
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            a.startActivity(open);
        }catch(RuntimeException ex){
            info("Installer unavailable","Android could not open the installer. Check permission to install apps, then select Updates again.");
        }
    }
}
