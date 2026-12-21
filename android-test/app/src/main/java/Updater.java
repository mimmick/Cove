package tv.cove.home;

import android.app.*;
import android.content.*;
import android.content.pm.*;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import android.widget.*;
import java.io.*;
import java.util.*;
import java.util.concurrent.*;

final class Updater {
    private final Activity a;
    private final SharedPreferences prefs;
    private final ExecutorService worker=Executors.newSingleThreadExecutor();
    private String version;
    private boolean checking,manual,visible,waiting,installing,browserOnly;
    private static final int SOURCES=44,INSTALL=46;
    private Release following;
    private final Release.Cache cache=new Release.Cache();
    private Release.Transfer transfer;
    private AlertDialog progress;
    private Release pending;
    private Runnable deferred;

    Updater(Activity activity){
        a=activity;
        prefs=a.getSharedPreferences("updates",0);
        try{version=a.getPackageManager().getPackageInfo(a.getPackageName(),0).versionName;}
        catch(Exception e){throw new IllegalStateException(e);}
    }
    String repo(){return prefs.getString("repo","mimmick/Cove");}
    boolean automatic(){return prefs.getBoolean("dailyChecks",false);}
    void toggleAutomatic(){
        boolean enable=!automatic();
        prefs.edit().putBoolean("dailyChecks",enable).apply();
        say(enable?"Automatic checks enabled, at most once daily.":"Automatic checks off. Manual checks still work.");refresh();
    }
    boolean hidden(){return prefs.getBoolean("hide",false);}
    void hide(boolean value){
        prefs.edit().putBoolean("hide",value).apply();
        say(value?"Startup prompts hidden. Manual checks still work.":"Startup prompts enabled.");
        refresh();
    }
    void resume(){visible=true;if(deferred!=null){Runnable r=deferred;deferred=null;r.run();}}
    void pause(){visible=false;}
    void close(){
        visible=false;deferred=null;
        if(transfer!=null)transfer.stop();
        if(progress!=null)progress.dismiss();
        worker.shutdownNow();
    }
    private void deliver(Runnable r){
        a.runOnUiThread(()->{if(!a.isDestroyed()&&!a.isFinishing()){if(visible)r.run();else deferred=r;}});
    }
    private void refresh(){((MainActivity)a).redraw();}
    private void say(String s){Toast.makeText(a,s,Toast.LENGTH_LONG).show();}
    private AlertDialog.Builder box(String title){return new AlertDialog.Builder(a).setTitle(title);}
    void versions(){
        if(transfer!=null||waiting||installing){say("Finish the current update first.");return;}
        box("Versions • "+repo()).setItems(new String[]{"Cove TV","Cove Player Browser","Edit repository address"},(d,i)->{
            if(i==2)edit();else loadVersions(i==1);
        }).setNegativeButton("Close",null).show();
    }
    private void loadVersions(boolean browser){
        String source=repo();
        Release.Transfer task=new Release.Transfer();transfer=task;
        AlertDialog loading=box("Finding stable releases…").setNegativeButton("Cancel",null)
            .setOnCancelListener(d->task.stop()).show();
        loading.getButton(-2).setOnClickListener(v->loading.cancel());
        worker.execute(()->{
            try{
                PackageInfo info=BrowserPackage.installed(a.getPackageManager(),BrowserPackage.ID,0);
                Release.Catalog c=new Release.Catalog(source,"home-v",version,info==null?null:info.versionName,BrowserPackage.abi(info));
                c.history=new ArrayList<>();
                task.load(c,cache);
                ArrayList<Release> choices=new ArrayList<>();
                Set<String> seen=new HashSet<>();
                for(Release r:c.history)if(r.browser()==browser&&seen.add(r.tag))choices.add(r);
                Collections.sort(choices,(x,y)->{
                    try{return Release.newer(x.tag,y.tag)?-1:Release.newer(y.tag,x.tag)?1:0;}
                    catch(IOException ignored){return 0;}
                });
                String current=browser?c.playerVersion:version;
                String[] labels=new String[choices.size()];
                for(int i=0;i<labels.length;i++){
                    Release r=choices.get(i);
                    labels[i]=r.tag+"   •   "+size(r)+(r.tag.equals(current)?"   •   Installed":
                        current!=null&&!Release.newer(r.tag,current)?"   •   Older":i==0?"   •   Latest":"");
                }
                deliver(()->{
                    transfer=null;if(!loading.isShowing())return;loading.dismiss();
                    if(choices.isEmpty()){say("No compatible stable releases found");return;}
                    box(browser?"Cove Player Browser":"Cove TV").setItems(labels,(dlg,index)->{
                        Release r=choices.get(index);
                        try{
                            if(r.tag.equals(current)){say("Already installed");return;}
                            if(current!=null&&!Release.newer(r.tag,current)){
                                box("Older version").setMessage("Android blocks installing this older build over your current app. Cove keeps your app and data in place.")
                                    .setPositiveButton("OK",null).show();return;
                            }
                            box("Install "+r.tag+"?").setMessage(source+" • "+size(r))
                                .setNegativeButton("Cancel",null).setPositiveButton("Download",(v,k)->start(r,null)).show();
                        }catch(IOException ex){say("Invalid version");}
                    }).setNegativeButton("Back",(d,i)->versions()).show();
                });
            }catch(Exception ex){deliver(()->{transfer=null;if(loading.isShowing()){loading.dismiss();say(error(ex));}});}
        });
    }
    void edit(){
        if(transfer!=null||waiting||installing){say("Finish the current update first.");return;}
        EditText input=new EditText(a);
        input.setSingleLine();input.setText(repo());input.selectAll();
        AlertDialog dialog=box("Public GitHub repository").setMessage("Enter owner/repository. Only published stable releases are checked.")
            .setView(input).setNegativeButton("Cancel",null).setPositiveButton("Save",null).show();
        dialog.getButton(-1).setOnClickListener(v->{
            String s=input.getText().toString().trim().replaceFirst("^https://github[.]com/","").replaceFirst("/$","");
            if(!Release.valid(s)){input.setError("Use owner/repository");return;}
            prefs.edit().putString("repo",s).apply();
            dialog.dismiss();refresh();say("Saved "+s);
        });
    }
    void check(boolean user){check(user,false);}
    void browser(){check(true,true);}
    private void check(boolean user,boolean onlyBrowser){
        if(!user){
            long now=System.currentTimeMillis(),last=prefs.getLong("lastAuto",0);
            if(!automatic()||(last>0&&now>=last&&now-last<86400000L))return;
            prefs.edit().putLong("lastAuto",now).apply();
        }
        if(checking){
            if(user){browserOnly=manual?browserOnly&&onlyBrowser:onlyBrowser;manual=true;say("Checking for updates…");}
            return;
        }
        if(transfer!=null||waiting||installing){if(user)say("An update is in progress.");return;}
        manual=user;browserOnly=onlyBrowser;checking=true;
        if(user)say(onlyBrowser?"Finding Cove Player Browser…":"Checking Cove TV and browser updates…");
        final String source=repo();
        final Release.Transfer task=new Release.Transfer();transfer=task;
        worker.execute(()->{
            try{
                PackageManager pm=a.getPackageManager();
                PackageInfo browser=BrowserPackage.installed(pm,BrowserPackage.ID,0);
                boolean legacy=browser==null&&BrowserPackage.installed(pm,BrowserPackage.LEGACY,0)!=null;
                String prefix=a.getPackageName().equals("tv.cove.home")?"v":"home-v";
                Release.Catalog catalog=new Release.Catalog(source,prefix,version,
                    browser==null?null:browser.versionName,BrowserPackage.abi(browser));
                task.load(catalog,cache);
                deliver(()->finish(catalog,legacy));
            }catch(Exception e){
                deliver(()->{
                    transfer=null;checking=false;
                    if(manual)box("Check failed").setMessage(error(e))
                        .setPositiveButton("Retry",(d,i)->check(true,browserOnly)).setNegativeButton("Close",null).show();
                });
            }
        });
    }
    private String error(Exception e){
        if(e instanceof java.net.UnknownHostException||e instanceof java.net.ConnectException)
            return "Could not reach GitHub. Check your internet connection.";
        if(e instanceof java.net.SocketTimeoutException)return "GitHub took too long. Try again later.";
        String reason=e.getMessage();
        return e instanceof IOException&&reason!=null&&reason.length()<140?reason:"Could not verify the update. Try again later.";
    }
    private String size(Release r){return ((r.size+1048575)/1048576)+" MB";}
    private void finish(Release.Catalog c,boolean legacy){
        transfer=null;checking=false;
        if(!repo().equals(c.repo)){if(manual)check(true,browserOnly);return;}
        if(!manual&&(!automatic()||hidden()||!c.actionable(false)))return;
        Release home=browserOnly?null:c.home;
        Release browser=!manual&&c.playerVersion==null?null:c.player;
        String text=browserOnly?c.summary().split("\n")[1]:c.summary();
        if(home==null&&browser==null){box("Software updates").setMessage(text).setPositiveButton("Close",null).show();return;}
        boolean fresh=browser!=null&&c.playerVersion==null;
        if(fresh&&legacy)text+="\n\nPlayer installs separately. The original blue browser and its data will stay on the TV.";
        if(browser!=null)text+="\n\nBrowser download   "+size(browser);
        if(home!=null)text+=(browser==null?"\n\n":"\n")+"Cove TV download   "+size(home);
        AlertDialog.Builder prompt=box("Software updates").setNegativeButton("Later",null);
        if(home!=null&&browser!=null){
            if(fresh){
                prompt.setPositiveButton("Update Cove TV",(d,i)->start(home,null))
                    .setNeutralButton("Install browser",(d,i)->start(browser,null));
            }else{
                text+="\n\nUpdate both installs the browser first. Android asks you to confirm each app.";
                prompt.setPositiveButton("Update both",(d,i)->start(browser,home))
                    .setNeutralButton("Choose one",(d,i)->box("Update one app")
                        .setItems(new String[]{"Cove TV "+home.tag,"Cove Player Browser "+browser.tag,"Cancel"},
                        (dlg,k)->{if(k==0)start(home,null);if(k==1)start(browser,null);}).show());
            }
        }else if(browser!=null){
            prompt.setPositiveButton(fresh?"Install browser":"Update browser",(d,i)->start(browser,null));
        }else prompt.setPositiveButton("Update Cove TV",(d,i)->start(home,null));
        if(!manual){
            CheckBox mute=new CheckBox(a);mute.setText("Hide future startup prompts");
            mute.setOnCheckedChangeListener((button,state)->hide(state));prompt.setView(mute);
        }
        prompt.setMessage(text).show();
    }
    private void start(Release first,Release second){
        if(transfer!=null||waiting||installing)return;
        pending=first;following=second;
        if(Build.VERSION.SDK_INT>=26&&!a.getPackageManager().canRequestPackageInstalls()){
            box("Allow installs from Cove").setMessage("Select the current Cove launcher, allow installs, then press Back to continue.")
                .setNegativeButton("Cancel",null).setPositiveButton("Open settings",(d,i)->{
                    try{
                        waiting=true;
                        a.startActivityForResult(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                            Uri.parse("package:"+a.getPackageName())),SOURCES);
                    }catch(RuntimeException e){waiting=false;say("Allow installs for this launcher in Google TV settings, then check again.");}
                }).show();
            return;
        }
        download();
    }
    void result(int request){
        if(request==SOURCES&&waiting){
            waiting=false;
            if(Build.VERSION.SDK_INT>=26&&!a.getPackageManager().canRequestPackageInstalls()){
                say("Update canceled. No files downloaded.");return;
            }
            deliver(this::download);
        }else if(request==INSTALL&&installing){
            installing=false;
            final Release sent=pending,next=following;
            pending=following=null;
            deliver(()->{
                PackageInfo now=BrowserPackage.installed(a.getPackageManager(),sent.browser()?BrowserPackage.ID:a.getPackageName(),0);
                boolean success=false;
                if(now!=null)try{success=!Release.newer(sent.tag,now.versionName);}catch(IOException ignored){}
                if(!success){
                    say(next==null?"Installation was not completed.":"Browser installation did not finish. Cove TV update paused.");
                    return;
                }
                UpdateFile.apk(a,UpdateFile.uri(a,sent.browser())).delete();
                if(next!=null)start(next,null);
                else say(sent.browser()?"Cove Player Browser "+sent.tag+" is installed.":"Cove TV is up to date.");
            });
        }
    }
    private void cancelDownload(Release.Transfer task){
        if(transfer!=task)return;
        task.stop();transfer=null;pending=following=null;deferred=null;
    }
    private void download(){
        Release r=pending;
        final Uri uri=UpdateFile.uri(a,r.browser());
        Release.Transfer task=new Release.Transfer();transfer=task;
        progress=box(r.browser()?"Cove Player Browser "+r.tag:"Cove TV "+r.tag)
            .setMessage("Checking local files…").setNegativeButton("Cancel",(d,i)->cancelDownload(task))
            .setOnCancelListener(d->cancelDownload(task)).show();
        worker.execute(()->{
            File file=UpdateFile.apk(a,uri),part=new File(file.getPath()+".part.apk");
            try{
                boolean cached=false;
                if(file.isFile()&&file.length()==r.size){
                    try(FileInputStream in=new FileInputStream(file)){task.verifyCopy(r,in,null,null);cached=true;}
                    catch(InterruptedIOException stop){throw stop;}
                    catch(IOException invalid){cached=false;}
                }
                if(!cached){
                    file.delete();part.delete();
                    if(a.getCacheDir().getUsableSpace()<r.size+16*1048576L)throw new IOException("Free up storage on the TV before updating.");
                    task.download(r,part,n->a.runOnUiThread(()->{
                        if(task==transfer)progress.setMessage(n==100?"Verifying update…":"Downloading "+size(r)+" · "+n+"%");
                    }));
                }
                if(task.canceled)return;
                verify(cached?file:part,r);
                if(!cached&&!part.renameTo(file))throw new IOException("Could not save installer.");
                if(!task.canceled)deliver(()->{
                    if(task!=transfer)return;
                    progress.dismiss();transfer=null;installing=true;
                    try{
                        Intent intent=new Intent(Intent.ACTION_VIEW).setDataAndType(uri,UpdateFile.MIME)
                            .putExtra(Intent.EXTRA_RETURN_RESULT,true).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                        a.startActivityForResult(intent,INSTALL);
                    }catch(RuntimeException e){installing=false;say("Android could not open the installer.");}
                });
            }catch(Exception e){
                if(!task.canceled)deliver(()->{
                    if(task!=transfer)return;
                    transfer=null;progress.dismiss();
                    box("Update failed").setMessage(error(e)).setPositiveButton("Close",null).show();
                });
            }finally{part.delete();}
        });
    }
    @SuppressWarnings("deprecation")
    private static Signature[] signers(PackageInfo p){
        if(Build.VERSION.SDK_INT>=28)return p.signingInfo==null?null:p.signingInfo.getApkContentsSigners();
        return p.signatures;
    }
    @SuppressWarnings("deprecation")
    private static long code(PackageInfo p){return Build.VERSION.SDK_INT>=28?p.getLongVersionCode():p.versionCode;}
    @SuppressWarnings("deprecation")
    private void verify(File file,Release r)throws Exception{
        PackageManager pm=a.getPackageManager();
        int flags=Build.VERSION.SDK_INT>=28?PackageManager.GET_SIGNING_CERTIFICATES:PackageManager.GET_SIGNATURES;
        String id=r.browser()?BrowserPackage.ID:a.getPackageName();
        PackageInfo current=BrowserPackage.installed(pm,id,flags),next=pm.getPackageArchiveInfo(file.getPath(),flags);
        if(next==null||!id.equals(next.packageName)||!r.tag.equals(next.versionName)||
            current!=null&&code(next)<=code(current)||current==null&&!r.browser())
            throw new IOException("The APK does not match the requested app or version.");
        Signature[] cert=signers(next);
        if(cert==null||cert.length==0||current!=null&&!Arrays.equals(signers(current),cert))
            throw new IOException("The signing certificate does not match the installed app.");
        if(r.browser()){
            if(cert.length!=1||!BrowserPackage.CERT.equals(Release.hex(java.security.MessageDigest.getInstance("SHA-256").digest(cert[0].toByteArray()))))
                throw new IOException("Unrecognized browser signing certificate.");
            try(java.util.zip.ZipFile zip=new java.util.zip.ZipFile(file)){
                if(zip.getEntry("lib/"+r.abi+"/libxul.so")==null)throw new IOException("Incorrect browser processor type.");
            }
        }
    }
}
