package tv.cove.home;

import tv.cove.input.Popup;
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
    private boolean checking,manual,visible,waiting,installing;
    /** Set when the check is for one app, such as its tile being opened before it is installed. */
    private Release.App only;
    private static final int SOURCES=44,INSTALL=46;
    private final ArrayDeque<Release> following=new ArrayDeque<>();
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
    private static String key(boolean browser){return browser?"browserBeta":"homeBeta";}
    boolean beta(boolean browser){return prefs.getBoolean(key(browser),false);}
    /** The chosen browser, or the one already installed until the person chooses. */
    boolean play(){return prefs.contains("browserPlay")?prefs.getBoolean("browserPlay",false):BrowserPackage.play(a.getPackageManager());}
    private boolean busy(){
        if(!checking&&transfer==null&&!waiting&&!installing)return false;
        say("Finish the current update first.");return true;
    }
    void chooseChannel(boolean browser){
        if(busy())return;
        Release.App app=browser?Release.App.PLAYER:Release.App.HOME;
        String[] rows={"Stable  ·  Finished releases","Beta  ·  Pre-releases too, as soon as they are out"};
        Popup.inputs(box(app.label+" releases").setSingleChoiceItems(rows,beta(browser)?1:0,(d,i)->{
            d.dismiss();
            if(beta(browser)==(i==1))return;
            prefs.edit().putBoolean(key(browser),i==1).apply();refresh();
            if(i==1)check(true,app);
            else say("Only stable releases from now on. A beta you already have stays until a newer stable release is out.");
        }).setNegativeButton("Close",null).show());
    }
    void chooseBrowser(){
        if(busy())return;
        String[] rows={"GitHub  ·  Mozilla engine and uBlock Origin","Google Play  ·  Android's own engine and a built-in ad blocker, much smaller"};
        Popup.inputs(box("Cove Player Browser version").setSingleChoiceItems(rows,play()?1:0,(d,i)->{
            d.dismiss();
            boolean installed=BrowserPackage.installed(a.getPackageManager(),BrowserPackage.ID,0)!=null;
            prefs.edit().putBoolean("browserPlay",i==1).apply();refresh();
            if(!installed||BrowserPackage.play(a.getPackageManager())!=(i==1))browser();
        }).setNegativeButton("Close",null).show());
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
        List<Release.App> apps=new ArrayList<>(Arrays.asList(Release.App.HOME,Release.App.PLAYER));
        if(BrowserPackage.supported())apps.addAll(Release.App.GAMES);
        String[] labels=new String[apps.size()+1];
        for(int i=0;i<apps.size();i++)labels[i]=apps.get(i).label;
        labels[apps.size()]="Edit repository address";
        Popup.inputs(box("Versions • "+repo()).setItems(labels,(d,i)->{
            if(i==apps.size())edit();else loadVersions(apps.get(i));
        }).setNegativeButton("Close",null).show());
    }
    private void loadVersions(Release.App app){
        String source=repo();
        Release.Transfer task=new Release.Transfer();transfer=task;
        AlertDialog loading=Popup.inputs(box("Finding releases…").setNegativeButton("Cancel",null)
            .setOnCancelListener(d->task.stop()).show());
        loading.getButton(-2).setOnClickListener(v->loading.cancel());
        worker.execute(()->{
            try{
                Release.Catalog c=catalog(source);
                c.history=new ArrayList<>();
                task.load(c,cache);
                ArrayList<Release> choices=new ArrayList<>();
                Set<String> seen=new HashSet<>();
                for(Release r:c.history)if(r.app==app&&seen.add(r.tag))choices.add(r);
                Collections.sort(choices,(x,y)->{
                    try{return Release.newer(x.tag,y.tag)?-1:Release.newer(y.tag,x.tag)?1:0;}
                    catch(IOException ignored){return 0;}
                });
                Release.Track track=c.track(app);
                String current=track.installed;
                boolean swap=track.swap;
                String[] labels=new String[choices.size()];
                for(int i=0;i<labels.length;i++){
                    Release r=choices.get(i);
                    labels[i]=r.tag+(r.beta?" beta":"")+"   •   "+size(r)+(r.tag.equals(current)&&!swap?"   •   Installed":
                        current!=null&&Release.newer(current,r.tag)?"   •   Older":i==0?"   •   Latest":"");
                }
                deliver(()->{
                    transfer=null;if(!loading.isShowing())return;loading.dismiss();
                    if(choices.isEmpty()){say("No compatible releases found");return;}
                    Popup.inputs(box(app.label+(track.play?" • Google Play version":"")).setItems(labels,(dlg,index)->{
                        Release r=choices.get(index);
                        try{
                            if(r.tag.equals(current)&&!swap){say("Already installed");return;}
                            if(current!=null&&Release.newer(current,r.tag)){
                                Popup.inputs(box("Older version").setMessage("Android blocks installing this older build over your current app. Cove keeps your app and data in place.")
                                    .setPositiveButton("OK",null).show());return;
                            }
                            Popup.inputs(box("Install "+r.tag+"?").setMessage(source+" • "+size(r))
                                .setNegativeButton("Cancel",null).setPositiveButton("Download",(v,k)->start(r)).show());
                        }catch(IOException ex){say("Invalid version");}
                    }).setNegativeButton("Back",(d,i)->versions()).show());
                });
            }catch(Exception ex){deliver(()->{transfer=null;if(loading.isShowing()){loading.dismiss();say(error(ex));}});}
        });
    }
    void edit(){
        if(transfer!=null||waiting||installing){say("Finish the current update first.");return;}
        EditText input=new EditText(a);
        input.setSingleLine();input.setText(repo());input.selectAll();
        AlertDialog dialog=Popup.inputs(box("Public GitHub repository").setMessage("Enter owner/repository. Cove checks the releases published there.")
            .setView(input).setNegativeButton("Cancel",null).setPositiveButton("Save",null).show());
        dialog.getButton(-1).setOnClickListener(v->{
            String s=input.getText().toString().trim().replaceFirst("^https://github[.]com/","").replaceFirst("/$","");
            if(!Release.valid(s)){input.setError("Use owner/repository");return;}
            prefs.edit().putString("repo",s).apply();
            dialog.dismiss();refresh();say("Saved "+s);
        });
    }
    void check(boolean user){check(user,null);}
    void browser(){check(true,Release.App.PLAYER);}
    void game(GamePackage game){
        for(Release.App app:Release.App.GAMES)if(app.game==game)check(true,app);
    }
    private void check(boolean user,Release.App app){
        if(!user){
            long now=System.currentTimeMillis(),last=prefs.getLong("lastAuto",0);
            if(!automatic()||(last>0&&now>=last&&now-last<86400000L))return;
            prefs.edit().putLong("lastAuto",now).apply();
        }
        if(checking){
            if(user){only=app;manual=true;say("Checking for updates…");}
            return;
        }
        if(transfer!=null||waiting||installing){if(user)say("An update is in progress.");return;}
        manual=user;only=app;checking=true;
        if(user)say(app==null?"Checking for Cove updates…":"Finding "+app.label+"…");
        final String source=repo();
        final Release.Transfer task=new Release.Transfer();transfer=task;
        worker.execute(()->{
            try{
                PackageManager pm=a.getPackageManager();
                PackageInfo browser=BrowserPackage.installed(pm,BrowserPackage.ID,0);
                boolean legacy=browser==null&&BrowserPackage.installed(pm,BrowserPackage.LEGACY,0)!=null;
                Release.Catalog catalog=catalog(source);
                task.load(catalog,cache);
                deliver(()->finish(catalog,legacy));
            }catch(Exception e){
                deliver(()->{
                    transfer=null;checking=false;
                    if(manual)Popup.inputs(box("Check failed").setMessage(error(e))
                        .setPositiveButton("Retry",(d,i)->check(true,only)).setNegativeButton("Close",null).show());
                });
            }
        });
    }
    private Release.Catalog catalog(String source){
        PackageManager pm=a.getPackageManager();
        PackageInfo browser=BrowserPackage.installed(pm,BrowserPackage.ID,0);
        List<Release.Track> games=new ArrayList<>();
        for(Release.App app:Release.App.GAMES){
            PackageInfo game=BrowserPackage.installed(pm,app.game.id,0);
            games.add(new Release.Track(app,app.game.prefix,game==null?null:game.versionName,BrowserPackage.abi(game)));
        }
        String prefix=a.getPackageName().equals("tv.cove.home")?"v":"home-v";
        Release.Track home=new Release.Track(Release.App.HOME,prefix,version,null),
            player=new Release.Track(Release.App.PLAYER,"player-v",browser==null?null:browser.versionName,BrowserPackage.abi(browser));
        home.beta=beta(false);player.beta=beta(true);player.play=play();
        player.swap=browser!=null&&player.play!=BrowserPackage.play(pm);
        return new Release.Catalog(source,home,player,games);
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
        if(!repo().equals(c.repo)){if(manual)check(true,only);return;}
        // A first install is offered only when asked for. A game's belongs to its tile in Games.
        List<Release> updates=new ArrayList<>();
        Release fresh=null;
        // Cove TV goes last because installing it closes this screen.
        List<Release.Track> order=new ArrayList<>();
        order.add(c.player);order.addAll(c.games);order.add(c.home);
        for(Release.Track t:order){
            if(t.next==null||only!=null&&only!=t.app)continue;
            if(t.installed!=null)updates.add(t.next);
            else if(manual&&(only==t.app||t.app==Release.App.PLAYER))fresh=t.next;
        }
        if(!manual&&(!automatic()||hidden()||updates.isEmpty()))return;
        Release.Track game=only!=null&&only.game!=null?c.track(only):null;
        String text=only!=null?c.track(only).summary():c.home.summary()+"\n"+c.player.summary();
        if(only==null)for(Release.Track t:c.games)if(t.installed!=null)text+="\n"+t.summary();
        if(game!=null&&game.installed==null&&game.next==null&&!game.incomplete)
            text=only.label+" is not available to download yet. Try again later.";
        String title=game!=null?only.label:"Software updates";
        if(updates.isEmpty()&&fresh==null){Popup.inputs(box(title).setMessage(text).setPositiveButton("Close",null).show());return;}
        List<Release> offers=new ArrayList<>(updates);
        if(fresh!=null)offers.add(0,fresh);
        if(fresh!=null&&fresh.app==Release.App.PLAYER&&legacy)text+="\n\nPlayer installs separately. The original blue browser and its data will stay on the TV.";
        if(c.player.swap&&offers.contains(c.player.next))
            text+="\n\nThis replaces the "+Release.Track.edition(!c.player.play)+" version. Each version keeps its own website sign-ins and ad blocker settings.";
        if(game!=null)text="Version "+offers.get(0).tag+"   ·   "+size(offers.get(0));
        else for(Release r:offers)text+=(r==offers.get(0)?"\n\n":"\n")+r.app.label+" download   "+size(r);
        AlertDialog.Builder prompt=box(title).setNegativeButton("Later",null);
        final Release install=fresh;
        if(offers.size()==1){
            Release r=offers.get(0);
            prompt.setPositiveButton((r==fresh?"Install ":r==c.player.next&&c.player.swap?"Switch ":"Update ")+r.app.label,(d,i)->start(r));
        }else if(updates.size()==1){
            Release r=updates.get(0);
            prompt.setPositiveButton("Update "+r.app.label,(d,i)->start(r))
                .setNeutralButton("Install browser",(d,i)->start(install));
        }else{
            text+="\n\nUpdates install one at a time. Android asks you to confirm each app.";
            String[] labels=new String[offers.size()+1];
            for(int i=0;i<offers.size();i++)labels[i]=offers.get(i).app.label+" "+offers.get(i).tag+(offers.get(i).beta?" beta":"");
            labels[offers.size()]="Cancel";
            prompt.setPositiveButton(updates.size()==2?"Update both":"Update all",(d,i)->start(updates.toArray(new Release[0])))
                .setNeutralButton("Choose one",(d,i)->Popup.inputs(box("Choose an app")
                    .setItems(labels,(dlg,k)->{if(k<offers.size())start(offers.get(k));}).show()));
        }
        if(!manual){
            CheckBox mute=new CheckBox(a);mute.setText("Hide future startup prompts");
            mute.setOnCheckedChangeListener((button,state)->hide(state));prompt.setView(mute);
        }
        Popup.inputs(prompt.setMessage(text).show());
    }
    private void start(Release... queue){
        if(transfer!=null||waiting||installing)return;
        following.clear();following.addAll(Arrays.asList(queue));
        pending=following.poll();
        if(Build.VERSION.SDK_INT>=26&&!a.getPackageManager().canRequestPackageInstalls()){
            Popup.inputs(box("Allow installs from Cove").setMessage("Select the current Cove launcher, allow installs, then press Back to continue.")
                .setNegativeButton("Cancel",null).setPositiveButton("Open settings",(d,i)->{
                    try{
                        waiting=true;
                        a.startActivityForResult(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                            Uri.parse("package:"+a.getPackageName())),SOURCES);
                    }catch(RuntimeException e){waiting=false;say("Allow installs for this launcher in Google TV settings, then check again.");}
                }).show());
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
            final Release sent=pending;
            final Release[] rest=following.toArray(new Release[0]);
            pending=null;following.clear();
            deliver(()->{
                PackageInfo now=BrowserPackage.installed(a.getPackageManager(),id(sent.app),0);
                boolean success=false;
                if(now!=null)try{success=!Release.newer(sent.tag,now.versionName)&&(sent.app!=Release.App.PLAYER||BrowserPackage.play(a.getPackageManager())==sent.play);}catch(IOException ignored){}
                if(!success){
                    say(rest.length==0?"Installation was not completed.":sent.app.label+" installation did not finish. Remaining updates paused.");
                    return;
                }
                UpdateFile.apk(a,sent.app).delete();
                if(rest.length>0)start(rest);
                else say(sent.app==Release.App.HOME?"Cove TV is up to date.":sent.app.label+" "+sent.tag+" is installed.");
            });
        }
    }
    private String id(Release.App app){
        return app==Release.App.HOME?a.getPackageName():app==Release.App.PLAYER?BrowserPackage.ID:app.game.id;
    }
    private void cancelDownload(Release.Transfer task){
        if(transfer!=task)return;
        task.stop();transfer=null;pending=null;following.clear();deferred=null;
    }
    private void download(){
        Release r=pending;
        final Uri uri=UpdateFile.uri(a,r.app);
        Release.Transfer task=new Release.Transfer();transfer=task;
        progress=Popup.inputs(box(r.app.label+" "+r.tag)
            .setMessage("Checking local files…").setNegativeButton("Cancel",(d,i)->cancelDownload(task))
            .setOnCancelListener(d->cancelDownload(task)).show());
        worker.execute(()->{
            File file=UpdateFile.apk(a,r.app),part=new File(file.getPath()+".part.apk");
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
                    Popup.inputs(box(r.app.label+" was not installed").setMessage(error(e)).setPositiveButton("Close",null).show());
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
    /** The same version of the other browser may be installed over this one. */
    private boolean swaps(Release r){return r.app==Release.App.PLAYER&&BrowserPackage.play(a.getPackageManager())!=r.play;}
    @SuppressWarnings("deprecation")
    private void verify(File file,Release r)throws Exception{
        PackageManager pm=a.getPackageManager();
        int flags=Build.VERSION.SDK_INT>=28?PackageManager.GET_SIGNING_CERTIFICATES:PackageManager.GET_SIGNATURES;
        String id=id(r.app);
        PackageInfo current=BrowserPackage.installed(pm,id,flags),next=pm.getPackageArchiveInfo(file.getPath(),flags);
        if(next==null||!id.equals(next.packageName)||!r.tag.equals(next.versionName)||
            current!=null&&(swaps(r)?code(next)<code(current):code(next)<=code(current))||current==null&&r.app==Release.App.HOME)
            throw new IOException("The APK does not match the requested app or version.");
        Signature[] cert=signers(next);
        if(cert==null||cert.length==0||current!=null&&!Arrays.equals(signers(current),cert))
            throw new IOException("The signing certificate does not match the installed app.");
        if(r.app!=Release.App.HOME){
            boolean browser=r.app==Release.App.PLAYER;
            if(cert.length!=1||!(browser?BrowserPackage.CERT:r.app.game.cert).equals(Release.hex(java.security.MessageDigest.getInstance("SHA-256").digest(cert[0].toByteArray()))))
                throw new IOException("Unrecognized signing certificate for "+r.app.label+".");
            try(java.util.zip.ZipFile zip=new java.util.zip.ZipFile(file)){
                boolean found=false;
                for(Enumeration<? extends java.util.zip.ZipEntry> e=zip.entries();!found&&e.hasMoreElements();){
                    String name=e.nextElement().getName();
                    found=browser?name.equals("lib/"+r.abi+(r.play?"/libcoveblock.so":"/libxul.so")):name.startsWith("lib/"+r.abi+"/");
                }
                if(!found)throw new IOException("Incorrect processor type for "+r.app.label+".");
            }
        }
    }
}
