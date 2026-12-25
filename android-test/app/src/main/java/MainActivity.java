package tv.cove.home;

import android.app.Activity;
import android.os.Bundle;
import android.content.*;
import android.content.pm.*;
import android.graphics.*;
import android.graphics.drawable.Drawable;
import android.view.*;
import android.webkit.*;
import android.widget.Toast;
import org.json.*;
import java.io.*;
import java.util.*;
import java.util.concurrent.*;
import tv.cove.input.*;

public class MainActivity extends Activity {
    @Override protected void onNewIntent(Intent intent){
        super.onNewIntent(intent);
        setIntent(intent);dismissSaver();
        if(ready && intent.hasCategory(Intent.CATEGORY_HOME))web.evaluateJavascript("returnHome()",null);
    }
    private boolean defaultHome(){
        Intent home=new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_HOME);
        ResolveInfo r=getPackageManager().resolveActivity(home,PackageManager.MATCH_DEFAULT_ONLY);
        return r!=null && r.activityInfo!=null && getPackageName().equals(r.activityInfo.packageName);
    }
    private void openSystem(String action){
        try{startActivity(new Intent(action));}
        catch(RuntimeException e){
            Toast.makeText(this,"This setting is unavailable. Try Settings → Accessibility → Cove TV Home.",Toast.LENGTH_LONG).show();
        }
    }
    private void requestHome(){
        if(android.os.Build.VERSION.SDK_INT>=29&&!defaultHome()){
            try{
                android.app.role.RoleManager rm=getSystemService(android.app.role.RoleManager.class);
                String role=android.app.role.RoleManager.ROLE_HOME;
                if(rm!=null && rm.isRoleAvailable(role)&&!rm.isRoleHeld(role)){
                    startActivityForResult(rm.createRequestRoleIntent(role),45);return;
                }
            }catch(RuntimeException ignored){}
        }
        openSystem(android.provider.Settings.ACTION_HOME_SETTINGS);
    }
    private void downloadOptimizer(){
        android.widget.EditText field=new android.widget.EditText(this);
        field.setSingleLine(true);
        field.setHint("https://troypoint.com/…apk");
        field.setInputType(android.text.InputType.TYPE_CLASS_TEXT|android.text.InputType.TYPE_TEXT_VARIATION_URI);
        new android.app.AlertDialog.Builder(this).setTitle("Download TV Optimizer")
            .setMessage("Paste the official direct HTTPS APK link from TROYPOINT. The Toolbox code opens a directory. Android will ask before installation.")
            .setView(field).setNegativeButton("Cancel",null).setPositiveButton("Download",(d,i)->{
                try{
                    java.net.URI u=new java.net.URI(field.getText().toString().trim());
                    String host=u.getHost()==null?"":u.getHost().toLowerCase(Locale.ROOT);
                    if(!"https".equalsIgnoreCase(u.getScheme())||u.getUserInfo()!=null||
                       !(host.equals("troypoint.com")||host.endsWith(".troypoint.com")||host.equals("troypointinsider.com")||host.endsWith(".troypointinsider.com"))||
                       !u.getPath().toLowerCase(Locale.ROOT).endsWith(".apk")){
                        Toast.makeText(this,"Use a direct TROYPOINT APK link.",Toast.LENGTH_LONG).show();return;
                    }
                    android.app.DownloadManager manager=(android.app.DownloadManager)getSystemService(DOWNLOAD_SERVICE);
                    android.app.DownloadManager.Request request=new android.app.DownloadManager.Request(android.net.Uri.parse(u.toASCIIString()))
                        .setTitle("TROYPOINT TV Optimizer").setMimeType("application/vnd.android.package-archive")
                        .setNotificationVisibility(android.app.DownloadManager.Request.VISIBILITY_VISIBLE_NOTIFY_COMPLETED);
                    if(android.os.Build.VERSION.SDK_INT>=29)request.setDestinationInExternalPublicDir(android.os.Environment.DIRECTORY_DOWNLOADS,"TV-Optimizer-"+System.currentTimeMillis()+".apk");
                    manager.enqueue(request);
                    Toast.makeText(this,"Download requested. Open Downloads when complete.",Toast.LENGTH_LONG).show();
                }catch(Exception ex){Toast.makeText(this,"Download unavailable. Try Downloader.",Toast.LENGTH_LONG).show();}
            }).show();
    }
    private void optimizer(){
        PackageManager pm=getPackageManager();
        Set<String> seen=new HashSet<>();
        List<String> labels=new ArrayList<>();
        List<Intent> choices=new ArrayList<>();
        Intent downloader=null;
        for(String category:new String[]{Intent.CATEGORY_LEANBACK_LAUNCHER,Intent.CATEGORY_LAUNCHER}){
            Intent query=new Intent(Intent.ACTION_MAIN).addCategory(category);
            for(ResolveInfo r:pm.queryIntentActivities(query,0)){
                ActivityInfo a=r.activityInfo;
                if(a==null||!a.exported||!seen.add(a.packageName))continue;
                String label=r.loadLabel(pm).toString();
                String key=(label+" "+a.applicationInfo.loadLabel(pm)+" "+a.packageName)
                    .toLowerCase(Locale.ROOT).replaceAll("[^a-z0-9]","");
                Intent launch=new Intent(query).setComponent(new ComponentName(a.packageName,a.name)).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                if("com.esaba.downloader".equals(a.packageName))downloader=launch;
                if(key.contains("tvoptimizer")||key.contains("troypoint")&&key.contains("optim")){
                    labels.add(label+" · "+a.packageName);choices.add(launch);
                }
            }
        }
        if(choices.size()==1&&labels.get(0).toLowerCase(Locale.ROOT).replaceAll("[^a-z]","").contains("troypoint")){
            openHelper(choices.get(0));return;
        }
        if(!choices.isEmpty()){
            new android.app.AlertDialog.Builder(this).setTitle("Select TROYPOINT TV Optimizer")
                .setItems(labels.toArray(new String[0]),(d,i)->openHelper(choices.get(i)))
                .setNegativeButton("Cancel",null).show();return;
        }
        final Intent dl=downloader;
        android.app.AlertDialog.Builder dialog=new android.app.AlertDialog.Builder(this)
            .setTitle("Install TROYPOINT TV Optimizer")
            .setMessage("Use an official APK link or try code 250931 in Downloader for the Toolbox. Optimizer may require early access. After installation, return here and choose Cove TV in the optimizer’s launcher settings.")
            .setNegativeButton("Close",null).setNeutralButton("Download from APK link",(d,i)->downloadOptimizer());
        if(dl!=null)dialog.setPositiveButton("Open Downloader",(d,i)->openHelper(dl));
        dialog.show();
    }
    private void openHelper(Intent i){
        try{startActivity(i);}
        catch(RuntimeException ex){Toast.makeText(this,"Unable to open app. Try opening it from Apps.",Toast.LENGTH_LONG).show();}
    }
    private void homeOptions(){
        SharedPreferences p=getSharedPreferences("home",0);
        String[] options={"Set Home button with TROYPOINT TV Optimizer",
            HomeService.active?"Cove TV Home redirect · Enabled":"Set up Home redirect",
            "Open on wake: "+(p.getBoolean("wake",true)?"On":"Off")+" (includes screensaver)","Ambient Mode settings","Android default Home settings","Cancel"};
        new android.app.AlertDialog.Builder(this).setTitle("Home button and startup")
            .setItems(options,(dialog,index)->{
                if(index==0)optimizer();
                if(index==4)requestHome();
                if(index==1)new android.app.AlertDialog.Builder(this).setTitle("Cove TV Home accessibility service")
                    .setMessage("If Google TV keeps opening, enable Cove TV Home in Accessibility. It detects the stock launcher and opens Cove. It cannot read screen contents or capture remote keys. Disable the service to stop. Google TV stays installed.")
                    .setNegativeButton("Cancel",null).setPositiveButton("Accessibility",(d,i)->openSystem(android.provider.Settings.ACTION_ACCESSIBILITY_SETTINGS)).show();
                if(index==3)ambientSettings();
                if(index==2){
                    boolean enable=!p.getBoolean("wake",true);
                    p.edit().putBoolean("wake",enable).apply();
                    Toast.makeText(this,enable?(HomeService.active?"Cove will open on wake.":"Enable Cove TV Home in Accessibility to open on wake."):"Open on wake disabled.",Toast.LENGTH_LONG).show();
                }
            }).show();
    }
    private WebView web;
    private HoverBridge hoverBridge;
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private volatile Map<String,Intent> targets = Collections.emptyMap();
    private volatile String catalog = "[]";
    private boolean ready;
    private Updater updater;
    void redraw(){if(ready)web.evaluateJavascript("render()",null);}
    private long lastScan,lastMedia;
    private boolean scanning,mediaBusy,dirty=true;
    private final Runnable retryScan=this::requestApps;
    private final BroadcastReceiver packages=new BroadcastReceiver(){
        @Override public void onReceive(Context c,Intent intent){
            dirty=true;web.removeCallbacks(retryScan);
            if(resumed)web.postDelayed(retryScan,350);
        }
    };
    private void requestApps(){
        if(!resumed||scanning||(!dirty&&android.os.SystemClock.elapsedRealtime()-lastScan<600000L))return;
        scanning=true;dirty=false;
        worker.execute(()->{
            boolean complete;
            try{complete=scan();}catch(RuntimeException ex){runOnUiThread(()->{scanning=false;dirty=true;});return;}
            final boolean finished=complete;
            runOnUiThread(()->{
                if(!finished)dirty=true;
                scanning=false;lastScan=android.os.SystemClock.elapsedRealtime();
                if(dirty&&resumed)web.postDelayed(retryScan,350);
            });
        });
    }
    private void requestMedia(boolean force){
        if(!resumed){pendingMedia=true;return;}
        if(mediaBusy||(!force&&lastMedia>0&&android.os.SystemClock.elapsedRealtime()-lastMedia<60000L))return;
        mediaBusy=true;
        worker.execute(()->{
            boolean complete=scanFiles();
            runOnUiThread(()->{
                mediaBusy=false;
                if(complete)lastMedia=android.os.SystemClock.elapsedRealtime();
                else if(resumed)requestMedia(true);
                else pendingMedia=true;
            });
        });
    }
    @Override protected void onPause(){stopStick();resumed=false;boardState(false);web.removeCallbacks(retryScan);dismissSaver();arm();updater.pause();web.onPause();super.onPause();}
    @Override protected void onActivityResult(int request,int result,Intent data){super.onActivityResult(request,result,data);updater.result(request);}
    private volatile String files="[]";
    private String[] permissions(){
        return android.os.Build.VERSION.SDK_INT>=33 ?
            new String[]{"android.permission.READ_MEDIA_VIDEO","android.permission.READ_MEDIA_AUDIO"} :
            new String[]{"android.permission.READ_EXTERNAL_STORAGE"};
    }
    private boolean scanFiles(){
        String[] perms=permissions();
        JSONArray items=new JSONArray();
        Map<String,Intent> media=new HashMap<>();
        for(int n=0;n<2;n++){
            if(checkSelfPermission(perms[Math.min(n,perms.length-1)])!=0)continue;
            android.net.Uri uri=n==0?android.provider.MediaStore.Video.Media.EXTERNAL_CONTENT_URI:
                android.provider.MediaStore.Audio.Media.EXTERNAL_CONTENT_URI;
            try(android.database.Cursor c=getContentResolver().query(uri,new String[]{"_id","_display_name","mime_type"},null,null,"date_added DESC")){
                while(c!=null && c.moveToNext()){
                    if(!resumed)return false;
                    android.net.Uri path=ContentUris.withAppendedId(uri,c.getLong(0));
                    String key=path.toString();
                    media.put(key,new Intent(Intent.ACTION_VIEW).setDataAndType(path,c.isNull(2)?(n==0?"video/*":"audio/*"):c.getString(2)).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION));
                    items.put(new JSONObject().put("id",key).put("name",c.isNull(1)?"Untitled":c.getString(1)).put("type",n==0?"Video":"Music"));
                }
            }catch(Exception ignored){}
        }
        playback=media;
        String next=items.toString();
        if(!next.equals(files)){
            files=next;
            runOnUiThread(()->{if(ready)web.evaluateJavascript("filesChanged()",null);});
        }
        return true;
    }
    private volatile Map<String,Intent> playback=Collections.emptyMap();
    @Override public void onRequestPermissionsResult(int code,String[] names,int[] results){
        super.onRequestPermissionsResult(code,names,results);
        if(code==72){
            Gallery.prefs(this).edit().putBoolean("ssid",checkSelfPermission("android.permission.ACCESS_FINE_LOCATION")==0).apply();
            new GallerySettings(this).show();return;
        }
        if(code==71){
            if(checkSelfPermission(Gallery.permission())==0)new GallerySettings(this).albums();
            else Toast.makeText(this,"Photo access is off. You can still use the bundled photos.",Toast.LENGTH_LONG).show();
            return;
        }
        requestMedia(true);
    }

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        // Read saved tiles while the WebView starts, so Home opens populated.
        worker.execute(this::restoreApps);
        getSharedPreferences("watchApps",0).registerOnSharedPreferenceChangeListener(playbackChanges);if(state!=null)restoreList=state.getString("listFocus","");
        updater=new Updater(this);if(state==null)updater.check(false);
        web = new WebView(this);
        ((android.hardware.input.InputManager)getSystemService(INPUT_SERVICE)).registerInputDeviceListener(devices,null);
        web.setOnHoverListener(hoverBridge=new HoverBridge(web));
        IntentFilter changes=new IntentFilter(Intent.ACTION_PACKAGE_ADDED);
        changes.addAction(Intent.ACTION_PACKAGE_REMOVED);changes.addAction(Intent.ACTION_PACKAGE_CHANGED);
        changes.addAction(Intent.ACTION_PACKAGE_REPLACED);changes.addDataScheme("package");
        if(android.os.Build.VERSION.SDK_INT>=33)registerReceiver(packages,changes,Context.RECEIVER_NOT_EXPORTED);
        else registerReceiver(packages,changes);
        web.setBackgroundColor(0xff38065b);
        web.getSettings().setJavaScriptEnabled(true);
        web.getSettings().setAllowFileAccess(false);
        web.getSettings().setAllowContentAccess(false);
        web.getSettings().setBlockNetworkLoads(true);
        web.addJavascriptInterface(new Bridge(),"Cove");
        web.setWebViewClient(new WebViewClient(){
            @Override public boolean shouldOverrideUrlLoading(WebView v,String url){return true;}
            @Override public boolean shouldOverrideUrlLoading(WebView v, WebResourceRequest req){return true;}
            @Override public void onPageFinished(WebView v,String url){ready=true; update();arm();boardState(resumed);}
        });
        setContentView(web);
        web.loadUrl("file:///android_asset/index.html");
    }
    @Override public void onWindowFocusChanged(boolean focus){
        super.onWindowFocusChanged(focus);focused=focus;if(!focus){stopStick();sticks.clear();oks.clear();}if(ready)web.evaluateJavascript("sportFocus("+focus+")",null);
        arm();if(focus) getWindow().getDecorView().setSystemUiVisibility(5894);
    }
    @Override protected void onResume(){
        super.onResume();resumed=true;web.onResume();arm();boardState(true);if(ready)web.evaluateJavascript("syncSites()",null);
        if(pendingMedia){pendingMedia=false;requestMedia(true);}
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        web.setKeepScreenOn(false);
        updater.resume();
        requestApps();
    }
    private void update(){if(ready) web.evaluateJavascript("refresh()",null);}
    // Average two narrow bands on the scan worker, not in the WebView during focus changes.
    private static String edgeArt(Bitmap image,ByteArrayOutputStream bytes){
        int[] pixels=new int[5152];
        image.getPixels(pixels,0,320,0,0,320,8);
        image.getPixels(pixels,2560,320,0,172,320,8);
        ArtPolicy.edgeColors(pixels);
        Bitmap edge=Bitmap.createBitmap(pixels,5120,16,16,2,Bitmap.Config.ARGB_8888);
        bytes.reset();edge.compress(Bitmap.CompressFormat.PNG,100,bytes);edge.recycle();
        return "data:image/png;base64,"+android.util.Base64.encodeToString(bytes.toByteArray(),2);
    }
    private AppCache appCache;
    private Map<String,AppCache.Entry> known=Collections.emptyMap();
    private volatile int appsRevision;
    private void restoreApps(){
        appCache=new AppCache(getFilesDir(),android.os.Build.FINGERPRINT+"|"+Locale.getDefault());
        known=appCache.read();
        if(known.isEmpty())return;
        Map<String,Intent> saved=new HashMap<>();
        for(AppCache.Entry e:known.values())if(!e.activity.isEmpty())saved.put(e.id,launchIntent(e.id,e.activity,e.leanback));
        targets=saved;
        catalog=AppCache.list(known.values());appsRevision++;
        runOnUiThread(this::update);
    }
    private static Intent launchIntent(String id,String activity,boolean leanback){
        return new Intent(Intent.ACTION_MAIN).addCategory(leanback?Intent.CATEGORY_LEANBACK_LAUNCHER:Intent.CATEGORY_LAUNCHER)
            .setClassName(id,activity).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED);
    }
    private static long updated(PackageManager pm,String id){
        try{return pm.getPackageInfo(id,0).lastUpdateTime;}catch(PackageManager.NameNotFoundException gone){return -1;}
    }
    private boolean scan(){
        PackageManager pm=getPackageManager();
        Map<String,Intent> found=new HashMap<>();
        Map<String,AppCache.Entry> tiles=new LinkedHashMap<>();
        boolean redrawn=false;
        Bitmap banner=null,small=null;
        ByteArrayOutputStream bytes=new ByteArrayOutputStream(16384);
        for(String category:new String[]{Intent.CATEGORY_LEANBACK_LAUNCHER,Intent.CATEGORY_LAUNCHER}){
            Intent query=new Intent(Intent.ACTION_MAIN).addCategory(category);
            boolean leanback=category.equals(Intent.CATEGORY_LEANBACK_LAUNCHER);
            for(ResolveInfo info:pm.queryIntentActivities(query,0)){
                if(!resumed)return false;
                ActivityInfo a=info.activityInfo;
                String id=a.packageName;
                if(!a.exported || id.equals(getPackageName()) || found.containsKey(id))continue;
                // Drawing and compressing artwork is the slow part. Repeat it only for changed apps.
                long updated=updated(pm,id);
                AppCache.Entry old=known.get(id);
                if(updated>=0&&old!=null&&old.matches(a.name,leanback,updated)){
                    tiles.put(id,old);found.put(id,launchIntent(id,a.name,leanback));continue;
                }
                boolean drawn=false;
                try {
                    JSONObject item=new JSONObject().put("id",id).put("name",info.loadLabel(pm).toString())
                        .put("game",(a.applicationInfo.flags & ApplicationInfo.FLAG_IS_GAME)!=0 ||
                            (android.os.Build.VERSION.SDK_INT>=26 && a.applicationInfo.category==ApplicationInfo.CATEGORY_GAME));
                    try{
                        Drawable icon=a.loadBanner(pm);
                        boolean wide=icon!=null && icon.getIntrinsicWidth()>icon.getIntrinsicHeight()*1.35;
                        if(!wide)icon=info.loadIcon(pm);
                        item.put("wide",wide);
                        int w=wide?320:96,h=wide?180:96;
                        Bitmap b=wide?banner:small;
                        if(b==null){
                            b=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888);
                            if(wide)banner=b;else small=b;
                        }else b.eraseColor(Color.TRANSPARENT);
                        icon.setBounds(0,0,w,h);
                        icon.draw(new Canvas(b));
                        if(wide)item.put("edge",edgeArt(b,bytes));
                        bytes.reset();
                        b.compress(wide?Bitmap.CompressFormat.JPEG:Bitmap.CompressFormat.PNG,92,bytes);
                        item.put("icon",(wide?"data:image/jpeg;base64,":"data:image/png;base64,")+android.util.Base64.encodeToString(bytes.toByteArray(),2));
                        drawn=true;
                    }catch(RuntimeException ignored){}
                    // An app whose artwork failed gets a stamp that never matches, so the next scan retries it.
                    tiles.put(id,new AppCache.Entry(id,a.name,leanback,drawn?updated:-1,item.toString()));
                    found.put(id,launchIntent(id,a.name,leanback));redrawn=true;
                }catch(Exception ignored){}
            }
        }
        // Cove's own apps keep a tile while they are not installed. Opening it offers the download.
        List<GamePackage> own=new ArrayList<>(Arrays.asList(GamePackage.ALL));
        own.add(0,null); // Cove Player Browser
        for(GamePackage game:own){
            String id=game!=null?game.id:BrowserPackage.ID;
            if(found.containsKey(id)||!BrowserPackage.supported())continue;
            long updated=updated(pm,getPackageName());
            AppCache.Entry old=known.get(id);
            if(old!=null&&old.matches("",false,updated)){tiles.put(id,old);continue;}
            try{
                Drawable art=getDrawable(game!=null?game.banner:R.drawable.web_banner);
                if(banner==null)banner=Bitmap.createBitmap(320,180,Bitmap.Config.ARGB_8888);
                art.setBounds(0,0,320,180);
                art.draw(new Canvas(banner));String edge=edgeArt(banner,bytes);bytes.reset();
                banner.compress(Bitmap.CompressFormat.JPEG,92,bytes);
                JSONObject item=new JSONObject().put("id",id).put("name",game!=null?game.name:"Cove Player Browser")
                    .put("wide",true).put("edge",edge).put("icon","data:image/jpeg;base64,"+android.util.Base64.encodeToString(bytes.toByteArray(),2));
                if(game!=null)item.put("game",true).put("get",true);
                tiles.put(id,new AppCache.Entry(id,"",false,updated,item.toString()));
                redrawn=true;
            }catch(Exception ignored){}
        }
        if(banner!=null)banner.recycle();if(small!=null)small.recycle();
        targets=found;
        boolean changed=redrawn||!new ArrayList<>(tiles.keySet()).equals(new ArrayList<>(known.keySet()));
        if(!changed)return true;
        known=tiles;
        String next=AppCache.list(tiles.values());
        if(!next.equals(catalog)){
            catalog=next;appsRevision++;
            runOnUiThread(this::update);
        }
        appCache.write(tiles.values());
        return true;
    }
    private void ambientSettings(){
        try{startActivity(new Intent(android.provider.Settings.ACTION_DREAM_SETTINGS));}
        catch(RuntimeException unavailable){openSystem(android.provider.Settings.ACTION_SETTINGS);}
    }
    private Gallery gallery;
    private volatile boolean resumed;
    private boolean pendingMedia;
    // Every button remembers which device pressed it, so one person's release never ends another's press.
    private final Presses consumed=new Presses(),oks=new Presses();
    private final Sticks sticks=new Sticks();
    private final android.hardware.input.InputManager.InputDeviceListener devices=new android.hardware.input.InputManager.InputDeviceListener(){
        public void onInputDeviceAdded(int id){PadLayout.forget();}
        public void onInputDeviceChanged(int id){PadLayout.forget();}
        // A controller that loses power never sends its releases.
        public void onInputDeviceRemoved(int id){
            PadLayout.forget();sticks.forget(id);consumed.forget(id);
            if(padDevice==id)stopStick();
            if(oks.forget(id)&&ready)web.evaluateJavascript("cancelOK()",null);
        }
    };
    private final Runnable idle=()->{if(resumed&&hasWindowFocus()&&ready&&gallery==null)startSaver();};
    private final Runnable releaseScreen=()->getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    private void arm(){
        if(web==null)return;
        web.removeCallbacks(idle);
        int seconds=Gallery.IDLE[Gallery.prefs(this).getInt("idle",3)];
        if(seconds>0&&resumed&&gallery==null&&hasWindowFocus())web.postDelayed(idle,seconds*1000L);
    }
    @Override public void onUserInteraction(){super.onUserInteraction();interaction=android.os.SystemClock.elapsedRealtime();arm();}
    void startSaver(){
        if(!resumed||gallery!=null)return;
        web.removeCallbacks(idle);
        boardState(false);web.evaluateJavascript("returnHome()",null);
        gallery=new Gallery(this);
        addContentView(gallery,new ViewGroup.LayoutParams(-1,-1));
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        web.postDelayed(releaseScreen,15*60*1000L);
    }
    private void dismissSaver(){
        if(gallery==null)return;
        web.removeCallbacks(releaseScreen);releaseScreen.run();
        ((ViewGroup)gallery.getParent()).removeView(gallery);
        gallery.close();gallery=null;web.requestFocus();arm();boardState(resumed);
    }
    @Override public boolean dispatchTouchEvent(MotionEvent event){
        if(gallery!=null){if(event.getAction()==MotionEvent.ACTION_UP)dismissSaver();return true;}
        if(ready&&event.getActionMasked()==MotionEvent.ACTION_DOWN){
            stopStick();
            web.evaluateJavascript(event.isFromSource(InputDevice.SOURCE_MOUSE)?"inputDevice('mouse')":"inputDevice('touch')",null);
        }
        return super.dispatchTouchEvent(event);
    }
    @Override public void onBackPressed(){if(gallery!=null)dismissSaver();else super.onBackPressed();}
    private final ScoreFeed feed=new ScoreFeed();
    private final ExecutorService scores=Executors.newSingleThreadExecutor();
    private volatile int epoch;
    void boardState(boolean visible){
        if(!visible){epoch++;feed.stop();artwork.stop();}
        if(ready)web.evaluateJavascript("boardState("+visible+")",null);
    }
    private String js(String s){return JSONObject.quote(s).replace("\u2028","\\u2028").replace("\u2029","\\u2029");}
    private volatile long interaction;
    private volatile int scoreEpoch;
    private volatile boolean focused;
    void download(String key,int ticket){download(key,ticket,false);}
    void download(String key,int ticket,boolean home){download(key,ticket,home,false);}
    void download(String key,int ticket,boolean home,boolean selected){
        int generation=epoch,round=scoreEpoch;
        scores.execute(()->{
            if(generation!=epoch||!resumed)return;
            if(home&&round!=scoreEpoch)return;
            if(home&&(!focused||(!selected&&android.os.SystemClock.elapsedRealtime()-interaction<4000))){
                runOnUiThread(()->{if(ready&&generation==epoch)web.evaluateJavascript("resumeScores()",null);});return;
            }
            String data;
            try{data=feed.fetch(key);}catch(Exception error){data="";}
            if(generation!=epoch||!resumed)return;
            // Bound each WebView message and keep network work off the main thread.
            for(int start=0;start<=data.length();start+=48000){
                if(generation!=epoch)return;
                int end=Math.min(start+48000,data.length());
                boolean last=end==data.length();
                String code="boardData("+ticket+","+js(data.substring(start,end))+","+last+")";
                runOnUiThread(()->{if(generation==epoch&&ready&&resumed)web.evaluateJavascript(code,null);});
                if(last)break;
            }
        });
    }
    void searchBoard(boolean shows){
        android.widget.EditText text=new android.widget.EditText(this);
        text.setSingleLine();text.setHint(shows?"Show title or keyword":"Team, league or event");
        text.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(60)});
        android.app.AlertDialog dialog=new android.app.AlertDialog.Builder(this).setTitle(shows?"Episode reminders":"Find a favorite").setView(text)
            .setNegativeButton("Cancel",null).setPositiveButton(shows?"Add":"Search",(d,i)->web.evaluateJavascript("boardSearch("+js(text.getText().toString().trim())+")",null)).create();
        text.setOnEditorActionListener((v,i,e)->{dialog.getButton(-1).performClick();return true;});
        dialog.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
        dialog.show();text.requestFocus();
    }
    private final ExecutorService posters=Executors.newSingleThreadExecutor();
    private final ScoreFeed artwork=new ScoreFeed();
    private final ExecutorService libraryData=Executors.newSingleThreadExecutor();
    private final ExecutorService libraryArt=Executors.newSingleThreadExecutor();
    private volatile String restoreList="";
    @Override protected void onSaveInstanceState(Bundle state){
        super.onSaveInstanceState(state);state.putString("listFocus",restoreList);
    }
    private void launchSite(String url,String label,String siteId,int season,int episode){
        if(!PinActivity.valid(url))return;
        Intent browser=new Intent("tv.cove.OPEN").setClassName(BrowserPackage.ID,"tv.cove.browser.BrowserActivity")
            .putExtra("url",url).putExtra("label",label).putExtra("coveSeason",season).putExtra("coveEpisode",episode);
        SharedPreferences prefs=getSharedPreferences("watchApps",0);
        SharedPreferences.Editor edit=prefs.edit().remove("visit").remove("manualS").remove("manualE").remove("answer").remove("snapshot").remove("elapsed").remove("returned");
        try{
            JSONObject watch=new JSONObject(getPreferences(0).getString("prefs","{}")).optJSONObject("watch");
            if((watch==null||watch.optBoolean("estimate",true))&&
               getPackageManager().checkSignatures(getPackageName(),BrowserPackage.ID)==PackageManager.SIGNATURE_MATCH){
                String token=UUID.randomUUID().toString();
                browser.putExtra("coveVisit",token);
                edit.putString("visit",token).putString("snapshot",new JSONObject().put("site",siteId).put("started",System.currentTimeMillis()).toString());
            }
        }catch(JSONException ignored){}
        edit.apply();
        startActivity(browser);
    }
    private void libraryResult(int generation,int ticket,String data){
        runOnUiThread(()->{if(ready&&resumed&&generation==epoch)
            web.evaluateJavascript("myList.result("+ticket+","+js(data)+")",null);});
    }
    private final SharedPreferences.OnSharedPreferenceChangeListener playbackChanges=(p,k)->{
        if("returned".equals(k)&&ready&&resumed)web.evaluateJavascript("myList.checkVisit()",null);
        if(("stamp".equals(k)||"webStamp".equals(k))&&ready&&resumed)web.evaluateJavascript("myList.homeState()",null);
    };
    public class Bridge {
        @JavascriptInterface public long watchStamp(){
            SharedPreferences p=getSharedPreferences("watchApps",0);
            long app=p.getBoolean("enabled",false)?p.getLong("stamp",p.contains("recent")?-1:0):0;
            return p.contains("webEvent")?Math.max(app,p.getLong("webStamp",0)):app;
        }
        @JavascriptInterface public String detectedShows(){
            SharedPreferences p=getSharedPreferences("watchApps",0);
            String apps=p.getBoolean("enabled",false)?p.getString("recent","[]"):"[]";
            if(!p.contains("webEvent"))return apps;
            try{return new org.json.JSONArray(apps).put(new JSONObject(p.getString("webEvent","{}"))).toString();}
            catch(Exception ignored){return apps;}
        }
        @JavascriptInterface public void webDetection(boolean enabled){
            SharedPreferences.Editor e=getSharedPreferences("watchApps",0).edit().putBoolean("webDetect",enabled);
            if(!enabled)e.remove("webEvent").remove("webStamp");
            e.apply();
        }
        @JavascriptInterface public void consumeWeb(long stamp){
            SharedPreferences p=getSharedPreferences("watchApps",0);
            if(p.getLong("webStamp",0)==stamp)p.edit().remove("webEvent").apply();
        }
        @JavascriptInterface public void watchOptions(){
            runOnUiThread(()->{
                SharedPreferences p=getSharedPreferences("watchApps",0);
                boolean enabled=p.getBoolean("enabled",false);
                android.app.AlertDialog.Builder d=new android.app.AlertDialog.Builder(MainActivity.this)
                    .setTitle("Detect shows  ·  "+(enabled?"On":"Off"))
                    .setMessage((enabled?(WatchSessions.connected?"Listener connected":"No listener connection. Check notification access.")+lastSession(p)+"\n\n":"")+
                        "Crunchyroll, Disney+, Paramount+, Hulu, Netflix and Prime Video. Android grants broad notification access. Cove reads playback metadata only, keeps recent titles locally and checks saved episode names. Unrecognized playback prompts you on return. Show details and manual searches use Cinemeta. Episode details depend on the app. No account history or other devices.")
                    .setNegativeButton("Cancel",null)
                    .setPositiveButton(enabled?"Turn off":"Enable and open settings",(v,i)->{
                        if(enabled){p.edit().putBoolean("enabled",false).remove("recent").remove("stamp").apply();return;}
                        p.edit().putBoolean("enabled",true).apply();watchSettings();
                    });
                if(enabled)d.setNeutralButton("Access settings",(v,i)->watchSettings());
                d.show();
            });
        }
        String lastSession(SharedPreferences p){
            try{
                JSONArray list=new JSONArray(p.getString("recent","[]"));
                JSONObject e=list.getJSONObject(list.length()-1);
                return "\nLast signal · "+e.optString("app")+"\n"+e.optString("name")+
                  (e.optInt("episode")>0?" · "+(e.optInt("season")>0?"S"+e.optInt("season"):"")+" E"+e.optInt("episode"):" · Title only");
            }catch(Exception ignored){return "\nNo playback detected yet.";}
        }
        void watchSettings(){
            try{startActivity(new Intent("android.settings.ACTION_NOTIFICATION_LISTENER_SETTINGS"));}
            catch(Exception e){Toast.makeText(MainActivity.this,"Check Google TV settings for Notification access. This TV may not offer it.",Toast.LENGTH_LONG).show();}
        }

        @JavascriptInterface public boolean nativeGuides(){return true;}
        @JavascriptInterface public long sourceRevision(){return getSharedPreferences("my-list",0).getLong("sourceRevision",0);}
        @JavascriptInterface public String library(){return getSharedPreferences("my-list",0).getString("titles","[]");}
        @JavascriptInterface public void saveLibrary(String data){getSharedPreferences("my-list",0).edit().putString("titles",data).apply();}
        @JavascriptInterface public String listFocus(){String value=restoreList;restoreList="";return value;}
        @JavascriptInterface public void clearFocusList(){restoreList="";}
        @JavascriptInterface public String returnVisit(){
            SharedPreferences p=getSharedPreferences("watchApps",0);
            long elapsed=p.getLong("elapsed",0);
            if(elapsed==0)return "";
            String snapshot=p.getString("snapshot","");
            String answer=p.getString("answer",null);
            boolean timed=p.getBoolean("timedPlayback",false);
            long age=System.currentTimeMillis()-p.getLong("returned",0);
            p.edit().remove("visit").remove("snapshot").remove("elapsed").remove("returned").remove("answer").apply();
            try{
                int steps=p.getInt("steps",0);
                int ms=p.getInt("manualS",0),mn=p.getInt("manualE",0);
                if(age>=0&&age<3600000&&(elapsed>=60000||steps>0||ms>0||answer!=null))return new JSONObject(snapshot)
                    .put("answer",answer==null?null:new JSONObject(answer)).put("manualS",ms).put("manualE",mn).put("steps",steps).put("declined",p.getBoolean("declined",false)).put("timedPlayback",timed).put("elapsed",elapsed).toString();
            }catch(Exception ignored){}
            return "";
        }
        @JavascriptInterface public void listOpen(String url,String title,String focus){openTitle(url,title,focus,null);}
        /** clues holds the episode names and other titles that let the player recognise what is on. */
        @JavascriptInterface public void openTitle(String url,String title,String focus,String clues){
            runOnUiThread(()->{
                try{
                    if(!PinActivity.valid(url))return;
                    restoreList=focus;
                    JSONObject item=new JSONObject(focus);
                    Intent browser=new Intent("tv.cove.OPEN").setClassName(BrowserPackage.ID,"tv.cove.browser.BrowserActivity")
                        .putExtra("url",url).putExtra("label",title).putExtra("coveSeason",item.optInt("season")).putExtra("coveEpisode",item.optInt("episode")).putExtra("coveCounts",item.optString("counts","{}"));
                    if(clues!=null){
                        JSONObject c=new JSONObject(clues);
                        browser.putExtra("coveNames",c.optString("names")).putExtra("coveShelf",c.optString("shelf"))
                            .putExtra("coveOriginal",c.optString("original")).putExtra("covePlaced",c.optBoolean("placed"));
                    }
                    SharedPreferences.Editor e=getSharedPreferences("watchApps",0).edit().remove("elapsed").remove("returned").remove("visit").remove("manualS").remove("manualE").remove("answer").remove("snapshot");
                    if(item.optInt("season")>0&&MediaCatalog.valid(item.optString("id"))&&
                        getPackageManager().checkSignatures(getPackageName(),BrowserPackage.ID)==PackageManager.SIGNATURE_MATCH){
                        String token=java.util.UUID.randomUUID().toString();
                        browser.putExtra("coveVisit",token);
                        e.putString("visit",token).putString("snapshot",focus);
                    }
                    e.apply();startActivity(browser);
                }
                catch(Exception e){restoreList="";Toast.makeText(MainActivity.this,"Update Cove Player Browser to open websites.",Toast.LENGTH_SHORT).show();}
            });
        }
        @JavascriptInterface public void browseSource(String id,String focus,String pin){
            if(!MediaCatalog.valid(id))return;
            runOnUiThread(()->{
                try{
                    PackageManager pm=getPackageManager();
                    if(pm.checkSignatures(getPackageName(),BrowserPackage.ID)!=PackageManager.SIGNATURE_MATCH||
                        pm.getPackageInfo(BrowserPackage.ID,0).versionCode<12)throw new IllegalStateException();
                    String url=null;
                    if(pin!=null&&!pin.isEmpty()){
                        JSONArray tiles=new JSONArray(sites());
                        for(int i=0;i<tiles.length();i++){
                            JSONObject t=tiles.getJSONObject(i);
                            if(pin.equals(t.optString("id")))url=t.optString("url");
                        }
                        if(!PinActivity.valid(url)){Toast.makeText(MainActivity.this,"Shortcut unavailable",Toast.LENGTH_SHORT).show();return;}
                    }
                    restoreList=focus;
                    startActivity(new Intent("tv.cove.PICK_SOURCE")
                        .setClassName(BrowserPackage.ID,"tv.cove.browser.BrowserActivity")
                        .putExtra("titleId",id).putExtra("startUrl",url));
                }catch(Exception e){
                    restoreList="";
                    Toast.makeText(MainActivity.this,"Update Cove Player Browser to 1.10.1 in Settings.",Toast.LENGTH_LONG).show();
                }
            });
        }
        @JavascriptInterface public boolean listURL(String url){return PinActivity.valid(url);}
        @JavascriptInterface public void subscriptions(int ticket,String type,String id,int season,int episode){
            if(!MediaCatalog.valid(id)||!("series".equals(type)||"movie".equals(type)))return;
            int generation=epoch;
            libraryData.execute(()->{
                if(!resumed||generation!=epoch)return;
                JSONArray offers=new JSONArray();
                String data="";
                try{
                    String suffix="series".equals(type)?":"+Math.max(1,season)+":"+Math.max(1,episode):"";
                    String path="https://watchhub.strem.io/stream/"+type+"/"+id+suffix+".json";
                    JSONArray rows=new JSONObject(new String(MediaCatalog.fetch(path,256000),"UTF-8")).getJSONArray("streams");
                    for(int i=0;i<rows.length();i++){
                        JSONObject x=rows.optJSONObject(i);
                        if(x==null||!java.util.Arrays.asList(x.optString("title").split(", *")).contains("Subscription"))continue;
                        offers.put(new JSONObject().put("name",x.optString("name")).put("link",x.optString("externalUrl")));
                    }
                    data=offers.toString();
                }catch(Exception ignored){}
                libraryResult(generation,ticket,data);
            });
        }
        @JavascriptInterface public void disneyOpen(String link,String title){
            int generation=epoch;
            libraryData.execute(()->{
                if(!resumed||generation!=epoch)return;
                SharedPreferences cache=getSharedPreferences("disneyTitles",0);
                String target=cache.getString(link,"");
                if(target.isEmpty()&&!link.isEmpty()){
                    target=DisneyTitle.resolve(link);
                    if(!target.equals(link)&&!target.isEmpty())cache.edit().putString(link,target).apply();
                }
                final String dest=target;
                runOnUiThread(()->{
                    if(!resumed||generation!=epoch)return;
                    String pkg="com.disney.disneyplus";
                    if(!dest.isEmpty())try{
                        startActivity(new Intent(Intent.ACTION_VIEW,android.net.Uri.parse(dest)).setPackage(pkg)
                            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_CLEAR_TOP));
                        return;
                    }catch(Exception ignored){}
                    try{
                        startActivity(new Intent(Intent.ACTION_SEARCH).setPackage(pkg).putExtra(android.app.SearchManager.QUERY,title));
                    }catch(Exception ignored){
                        Toast.makeText(MainActivity.this,"Disney+ link unavailable. Search for "+title,Toast.LENGTH_LONG).show();
                        launch(pkg);
                    }
                });
            });
        }
        @JavascriptInterface public void openSubscription(String pkg,String link){
            if(!PlaybackInfo.supported(pkg))return;
            runOnUiThread(()->{
                try{
                    android.net.Uri uri=android.net.Uri.parse(link);
                    if("https".equals(uri.getScheme())&&uri.getHost()!=null){
                        startActivity(new Intent(Intent.ACTION_VIEW,uri).setPackage(pkg));return;
                    }
                }catch(Exception ignored){}
                launch(pkg);
            });
        }
        @JavascriptInterface public void listFetch(int ticket,String type,String id,String query){
            int generation=epoch;
            libraryData.execute(()->{
                if(!resumed||generation!=epoch)return;
                String data="";
                try{data=MediaCatalog.request(type,id,query);}catch(Exception ignored){}
                libraryResult(generation,ticket,data);
            });
        }
        @JavascriptInterface public void listImage(int ticket,String id,boolean wide){
            int generation=epoch;
            libraryArt.execute(()->{
                if(!resumed||generation!=epoch)return;
                String data="";
                try{data=ListArt.load(getCacheDir(),id,wide);}catch(Exception ignored){}
                libraryResult(generation,ticket,data);
            });
        }
        @JavascriptInterface public void listInput(String label,String value,int cap){
            runOnUiThread(()->{
                android.widget.EditText text=new android.widget.EditText(MainActivity.this);
                text.setSingleLine();
                if(cap==4096)text.setInputType(android.text.InputType.TYPE_CLASS_TEXT|android.text.InputType.TYPE_TEXT_VARIATION_URI);
                text.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(cap)});
                text.setText(value);text.setSelectAllOnFocus(true);
                android.app.AlertDialog dialog=new android.app.AlertDialog.Builder(MainActivity.this)
                    .setTitle(label).setView(text).setNegativeButton("Cancel",null)
                    .setPositiveButton(cap==100?"Search":"Save",(d,i)->web.evaluateJavascript("myList.input("+js(text.getText().toString().trim())+")",null)).create();
                text.setOnEditorActionListener((v,i,e)->{dialog.getButton(-1).performClick();return true;});
                dialog.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
                dialog.show();text.requestFocus();
            });
        }

        @JavascriptInterface public void trailer(String id){
            if(id==null||!id.matches("[A-Za-z0-9_-]{11}"))return;
            runOnUiThread(()->{
                if(!resumed)return;
                String url="https://www.youtube.com/watch?v="+id;
                try{startActivity(new Intent(Intent.ACTION_VIEW,android.net.Uri.parse(url)));}
                catch(Exception unavailable){
                    try{startActivity(new Intent("tv.cove.OPEN").setClassName(BrowserPackage.ID,"tv.cove.browser.BrowserActivity").putExtra("url",url).putExtra("label","Trailer"));}
                    catch(Exception error){Toast.makeText(MainActivity.this,"Install YouTube or Cove Player to play trailers.",Toast.LENGTH_SHORT).show();}
                }
            });
        }
        @JavascriptInterface public void poster(String url,int ticket){
            if(!resumed||url==null||url.length()>1000||!url.matches("https://(resizing[.]flixster[.]com|static[.]tvmaze[.]com|i[.]ytimg[.]com|a[.]espncdn[.]com)/[A-Za-z0-9_.:/=-]+"))return;
            int generation=epoch;
            posters.execute(()->{
                if(!resumed||generation!=epoch)return;
                String value="";
                try{
                    File dir=new File(getCacheDir(),"posters");dir.mkdirs();
                    File file=new File(dir,UUID.nameUUIDFromBytes(url.getBytes("UTF-8")).toString());
                    byte[] data;
                    if(file.exists()&&file.length()>0&&file.length()<350000&&System.currentTimeMillis()-file.lastModified()<14L*86400000){
                        data=new byte[(int)file.length()];try(DataInputStream in=new DataInputStream(new FileInputStream(file))){in.readFully(data);}
                    }else{
                        data=artwork.bytes(url,340000);
                        BitmapFactory.Options o=new BitmapFactory.Options();o.inJustDecodeBounds=true;
                        BitmapFactory.decodeByteArray(data,0,data.length,o);
                        if(o.outWidth<=0||o.outHeight<=0||o.outWidth>1200||o.outHeight>1400)throw new IOException();
                        File[] files=dir.listFiles();
                        if(files!=null&&files.length>=60){Arrays.sort(files,(a,b)->Long.compare(a.lastModified(),b.lastModified()));for(int i=0;i<=files.length-60;i++)files[i].delete();}
                        try(FileOutputStream out=new FileOutputStream(file)){out.write(data);}
                    }
                    value=android.util.Base64.encodeToString(data,android.util.Base64.NO_WRAP);
                }catch(Exception ignored){}
                final String payload=value;
                runOnUiThread(()->{if(ready&&resumed&&generation==epoch)web.evaluateJavascript("posterReady("+ticket+",'"+payload+"')",null);});
            });
        }
        @JavascriptInterface public void searchBoard(){runOnUiThread(()->MainActivity.this.searchBoard(false));}
        @JavascriptInterface public void addShow(){runOnUiThread(()->MainActivity.this.searchBoard(true));}
        @JavascriptInterface public String board(){return getSharedPreferences("sport",0).getString("board","{}");}
        @JavascriptInterface public void saveBoard(String json){if(json.length()<2000000)getSharedPreferences("sport",0).edit().putString("board",json).apply();}
        @JavascriptInterface public void pauseScores(){scoreEpoch++;}
        @JavascriptInterface public void cachedCover(int ticket,String id){
            if(!MediaCatalog.valid(id))return;
            int generation=epoch;
            libraryArt.execute(()->{
                if(!resumed||generation!=epoch)return;
                String data="";
                try{
                    File f=new File(new File(getCacheDir(),"my-list"),id+".jpg");
                    if(f.isFile())data=android.util.Base64.encodeToString(MediaCatalog.read(new FileInputStream(f),500000),android.util.Base64.NO_WRAP);
                }catch(Exception ignored){}
                libraryResult(generation,ticket,data);
            });
        }
        @JavascriptInterface public void bannerScores(String key,int ticket){if(key!=null&&key.length()<100&&resumed)download(key,ticket,true,true);}
        @JavascriptInterface public void homeScores(String key,int ticket){if(key!=null&&key.length()<100&&resumed)download(key,ticket,true);}
        @JavascriptInterface public void scores(String key,int ticket){if(key!=null&&key.length()<100&&resumed)download(key,ticket);}
        @JavascriptInterface public String sites(){return getSharedPreferences("tiles",0).getString("sites","[]");}
        @JavascriptInterface public void site(String id,double value){
            long design=(long)value;
            if(value!=design||design< -1||design>=316466533417008L)return;
            try{
                JSONArray list=new JSONArray(sites());
                for(int i=0;i<list.length();i++){
                    JSONObject t=list.getJSONObject(i);if(!t.getString("id").equals(id))continue;
                    if(design<0)list.remove(i);else t.put("design",design);
                    getSharedPreferences("tiles",0).edit().putString("sites",list.toString()).apply();break;
                }
            }catch(Exception ignored){}
        }
        @JavascriptInterface public void gallerySettings(){runOnUiThread(()->new GallerySettings(MainActivity.this).show());}
        @JavascriptInterface public void ambient(){runOnUiThread(MainActivity.this::startSaver);}
        @JavascriptInterface public String version(){try{return getPackageManager().getPackageInfo(getPackageName(),0).versionName;}catch(Exception e){return "";}}
        @JavascriptInterface public void homeSettings(){runOnUiThread(MainActivity.this::homeOptions);}
        @JavascriptInterface public boolean compactArt(){return !android.os.Process.is64Bit()||((android.app.ActivityManager)getSystemService(ACTIVITY_SERVICE)).isLowRamDevice();}
        @JavascriptInterface public String repository(){return updater.repo();}
        @JavascriptInterface public boolean muted(){return updater.hidden();}
        @JavascriptInterface public boolean automatic(){return updater.automatic();}
        @JavascriptInterface public void updates(String cmd){runOnUiThread(()->{if("auto".equals(cmd))updater.toggleAutomatic();else if("check".equals(cmd))updater.check(true);else if("repo".equals(cmd))updater.versions();else if("mute".equals(cmd))updater.hide(!updater.hidden());});}
        @JavascriptInterface public void loadMedia(){runOnUiThread(()->requestMedia(false));}
        @JavascriptInterface public String files(){return files;}
        @JavascriptInterface public void connect(){runOnUiThread(()->{for(String p:permissions())if(checkSelfPermission(p)!=0){requestPermissions(permissions(),7);return;}requestMedia(true);});}
        @JavascriptInterface public String apps(){return catalog;}
        @JavascriptInterface public int appsRevision(){return appsRevision;}
        @JavascriptInterface public String read(){return getPreferences(0).getString("prefs","{}");}
        @JavascriptInterface public void save(String s){getPreferences(0).edit().putString("prefs",s).apply();}
        @JavascriptInterface public void launch(String id){launchPin(id,0,0);}
        @JavascriptInterface public void launchPin(String id,int season,int episode){
            runOnUiThread(()->{
                Intent i=id.equals("@settings")?new Intent(android.provider.Settings.ACTION_SETTINGS):targets.get(id);
                if(id.startsWith("site:")){
                    try{
                        JSONArray list=new JSONArray(sites());
                        for(int n=0;n<list.length();n++){
                            JSONObject t=list.getJSONObject(n);
                            if(!id.equals(t.optString("id"))||!PinActivity.valid(t.optString("url")))continue;
                            launchSite(t.getString("url"),t.optString("name"),id,season,episode);return;
                        }
                    }catch(Exception ignored){}
                    Toast.makeText(MainActivity.this,"Update Cove Player Browser to open websites.",Toast.LENGTH_SHORT).show();return;
                }
                if(BrowserPackage.ID.equals(id)){
                    i=getPackageManager().getLeanbackLaunchIntentForPackage(id);
                    if(i==null){updater.browser();return;}
                }
                GamePackage game=GamePackage.find(id);
                if(game!=null&&i==null){updater.game(game);return;}
                if(i==null)i=playback.get(id);
                if(i==null&&PlaybackInfo.supported(id))i=getPackageManager().getLeanbackLaunchIntentForPackage(id);
                try{if(i!=null){startActivity(i);return;}}catch(RuntimeException ignored){}
                Toast.makeText(MainActivity.this,"Unable to open. Check for a compatible app.",Toast.LENGTH_SHORT).show();
            });
        }
        @JavascriptInterface public void exit(){runOnUiThread(()->{if(!defaultHome()&&!HomeService.active)finish();});}
    }
    private int padDirection,padDevice=-1,padTicks;
    private String padPrefix="inputDevice('pad');";
    private long lastMouse;
    private final Runnable padRepeat=new Runnable(){
        public void run(){
            if(padDirection==0||InputDevice.getDevice(padDevice)==null||!ready||!resumed||!focused||gallery!=null){stopStick();return;}
            arm();web.evaluateJavascript(InputHints.press(padPrefix,padDirection),null);
            web.postDelayed(this,Math.max(105,185-15*(padTicks=Math.min(6,padTicks+1))));
        }
    };
    private void stopStick(){padDirection=0;padTicks=0;padDevice=-1;if(web!=null)web.removeCallbacks(padRepeat);}
    static int direction(float x,float y,int previous){
        // A new direction must cross the outer threshold. A held direction
        // survives small axis fluctuations, even near a diagonal.
        float ax=Math.abs(x),ay=Math.abs(y);
        float held=previous==21?-x:previous==22?x:previous==19?-y:previous==20?y:0;
        float cross=previous>=21?ay:ax;
        if(held>=.42f&&(cross<.63f||cross<held+.18f))return previous;
        if(Math.max(ax,ay)<.63f)return 0;
        if(ax>ay)return x<0?21:22;
        return y<0?19:20;
    }
    @Override public boolean dispatchGenericMotionEvent(MotionEvent event){
        if(ready&&event.isFromSource(InputDevice.SOURCE_JOYSTICK)&&event.getActionMasked()==MotionEvent.ACTION_MOVE){
            if(!focused||!resumed){stopStick();sticks.clear();return true;}
            // Each controller has its own stick and D-pad, so one lying on the table never stops the one in use.
            // Use the latest sample only. Never replay a Bluetooth batch, and never let Android add a second press.
            Sticks.Pad pad=sticks.of(event.getDeviceId());
            pad.hat=Sticks.hat(event.getAxisValue(MotionEvent.AXIS_HAT_X),event.getAxisValue(MotionEvent.AXIS_HAT_Y),pad.hat);
            int d=pad.hat!=0?pad.hat:direction(event.getAxisValue(MotionEvent.AXIS_X),event.getAxisValue(MotionEvent.AXIS_Y),pad.arrow);
            if(d==pad.arrow)return true;
            pad.arrow=d;
            if(gallery!=null){if(d==21||d==22)gallery.control(d);else if(d!=0)dismissSaver();return true;}
            if(d==0){if(padDevice==pad.device)stopStick();return true;}
            stopStick();padDirection=d;padDevice=pad.device;padPrefix=InputHints.pad(event.getDevice());
            if(hoverBridge!=null)hoverBridge.rest();
            arm();web.evaluateJavascript(InputHints.press(padPrefix,d),null);web.postDelayed(padRepeat,355);
            return true;
        }
        if(event.isFromSource(InputDevice.SOURCE_MOUSE)||event.isFromSource(InputDevice.SOURCE_TOUCHPAD)){
            int action=event.getActionMasked();
            if(ready&&(action==MotionEvent.ACTION_SCROLL||action==MotionEvent.ACTION_BUTTON_PRESS)){
                stopStick();web.evaluateJavascript("inputDevice('mouse')",null);
            }
            long now=android.os.SystemClock.uptimeMillis();
            if(gallery!=null){if(event.getActionMasked()==MotionEvent.ACTION_SCROLL)dismissSaver();return true;}
            if(now-lastMouse>500){lastMouse=now;arm();}
        }
        return super.dispatchGenericMotionEvent(event);
    }
    private int pressing;
    // A held arrow waits for the page to finish the last step, so it stops when the key is released.
    private void pressKey(String code,boolean repeat){
        if(repeat&&pressing>0)return;
        if(!repeat)pressing=0;
        pressing++;
        web.evaluateJavascript(code,done->{if(pressing>0)pressing--;});
    }
    @Override public boolean dispatchKeyEvent(KeyEvent pressed){
        if(hoverBridge!=null)hoverBridge.rest();
        KeyEvent e=PadLayout.event(pressed);
        int k=e.getKeyCode(),by=e.getDeviceId();
        if(e.getAction()==KeyEvent.ACTION_UP&&consumed.remove(by,k))return true;
        if(gallery!=null){
            if(k==24||k==25||k==164||k==26||k==3)return super.dispatchKeyEvent(e);
            if(e.getAction()==KeyEvent.ACTION_DOWN&&e.getRepeatCount()==0){
                consumed.add(by,k);
                if(k==21||k==22||k==85)gallery.control(k);else dismissSaver();
            }
            return true;
        }
        if(e.getAction()==KeyEvent.ACTION_DOWN){
            if(padDirection!=0)stopStick();
            arm();
        }
        if(ready){
            int shortcut=0;
            switch(k){
                case KeyEvent.KEYCODE_SPACE:case KeyEvent.KEYCODE_NUMPAD_ENTER:k=23;break;
                case KeyEvent.KEYCODE_ESCAPE:case KeyEvent.KEYCODE_DEL:k=4;break;
                case KeyEvent.KEYCODE_BUTTON_START:case KeyEvent.KEYCODE_M:case KeyEvent.KEYCODE_F2:k=82;break;
                case KeyEvent.KEYCODE_TAB:shortcut=e.isShiftPressed()?-1:1;break;
                case KeyEvent.KEYCODE_BUTTON_L1:case KeyEvent.KEYCODE_PAGE_UP:shortcut=-1;break;
                case KeyEvent.KEYCODE_BUTTON_R1:case KeyEvent.KEYCODE_PAGE_DOWN:shortcut=1;break;
                case KeyEvent.KEYCODE_BUTTON_Y:case KeyEvent.KEYCODE_SEARCH:shortcut=2;break;
                case KeyEvent.KEYCODE_F:if(e.isCtrlPressed())shortcut=2;break;
                case KeyEvent.KEYCODE_MOVE_HOME:shortcut=3;break;
            }
            if(shortcut!=0){
                if(e.getAction()==0&&e.getRepeatCount()==0)web.evaluateJavascript(InputHints.prefix(e)+"shortcutInput("+shortcut+")",null);
                return true;
            }
        }
        if(ready && ((k>=19 && k<=23)||k==66||k==4||k==96||k==97||k==82||k==99)){
            if(k==23||k==66||k==96){
                if(e.getAction()==1){
                    if(oks.remove(by,k))web.evaluateJavascript(e.isCanceled()?"cancelOK()":"releaseOK()",null);
                    return true;
                }
                if(e.getRepeatCount()==0){
                    // Someone else is still holding OK. Finish that press first, so neither is lost.
                    if(!oks.isEmpty()){oks.clear();web.evaluateJavascript("releaseOK()",null);}
                    oks.add(by,k);
                }
            }
            if(e.getAction()==0 && (e.getRepeatCount()==0 || (k>=19 && k<=22)))
                pressKey(InputHints.press(InputHints.prefix(e),k),e.getRepeatCount()>0);
            return true;
        }
        if(ready&&e.getAction()==KeyEvent.ACTION_DOWN&&e.getRepeatCount()==0)
            web.evaluateJavascript(InputHints.prefix(e),null);
        return super.dispatchKeyEvent(e);
    }
    @Override protected void onDestroy(){((android.hardware.input.InputManager)getSystemService(INPUT_SERVICE)).unregisterInputDeviceListener(devices);getSharedPreferences("watchApps",0).unregisterOnSharedPreferenceChangeListener(playbackChanges);unregisterReceiver(packages);web.removeCallbacks(retryScan);resumed=false;dismissSaver();web.removeCallbacks(idle);ready=false;updater.close();worker.shutdownNow();posters.shutdownNow();scores.shutdownNow();libraryData.shutdownNow();libraryArt.shutdownNow();web.destroy();super.onDestroy();}
}
