package tv.cove.browser;

import tv.cove.input.Popup;
import android.app.AlertDialog;
import android.os.SystemClock;
import android.view.*;
import java.util.*;
import org.json.JSONObject;
import org.mozilla.geckoview.*;

/** Mozilla's GeckoView with the real uBlock Origin. */
final class GeckoEngine extends Engine {
    private static final String ID="uBlock0@raymondhill.net";
    private static final String XPI="https://addons.mozilla.org/firefox/downloads/file/5316374/ublock_origin-1.77.4.xpi";
    private final GeckoRuntime runtime;
    private GeckoView page;
    private GeckoSession session;
    private WebExtensionController extensions;
    private WebExtension blocker;
    private boolean playerReady,extensionReady,busy;
    GeckoEngine(BrowserActivity owner){super(owner);runtime=GeckoRuntime.getDefault(owner.getApplicationContext());}
    @Override View view(){return page=new GeckoView(a);}

    private static final class PageMedia implements Media {
        final MediaSession m;
        PageMedia(MediaSession session){m=session;}
        public boolean isActive(){return m.isActive();}
        public void play(){m.play();}
        public void pause(){m.pause();}
        public void seekForward(){m.seekForward();}
        public void seekBackward(){m.seekBackward();}
        public void nextTrack(){m.nextTrack();}
        public void previousTrack(){m.previousTrack();}
    }
    private Media media(MediaSession m){
        return a.activeMedia instanceof PageMedia&&((PageMedia)a.activeMedia).m==m?a.activeMedia:new PageMedia(m);
    }
    /** Passes the lines of one page script to its part of the app. */
    private final class Lines implements WebExtension.MessageDelegate {
        final String name;
        final boolean top;
        final Listener listener;
        Lines(String name,boolean top,Listener listener){this.name=name;this.top=top;this.listener=listener;}
        @Override public void onConnect(WebExtension.Port p){
            if(p.sender.session!=session||top&&!p.sender.isTopLevel()||!name.equals(p.name)){p.disconnect();return;}
            Line line=new Line(){
                public void send(JSONObject message){p.postMessage(message);}
                public void close(){p.disconnect();}
            };
            p.setDelegate(new WebExtension.PortDelegate(){
                @Override public void onPortMessage(Object message,WebExtension.Port from){if(message instanceof JSONObject)listener.heard(line,(JSONObject)message);}
                @Override public void onDisconnect(WebExtension.Port from){listener.closed(line);}
            });
            listener.opened(line,p.sender.url);
        }
    }
    @Override void start(){
        // D-pad clicks are single taps. Avoid delaying them for double-tap zoom.
        runtime.getSettings().setDoubleTapZoomingEnabled(false);
        session=new GeckoSession(new GeckoSessionSettings.Builder().suspendMediaWhenInactive(true).build());
        session.setMediaSessionDelegate(new MediaSession.Delegate(){
            public void onMetadata(GeckoSession s,MediaSession m,MediaSession.Metadata meta){a.mediaNamed(meta.title,meta.album);}
            public void onPositionState(GeckoSession s,MediaSession m,MediaSession.PositionState pos){a.mediaPosition(pos.position,pos.duration,pos.playbackRate);}
            public void onPlay(GeckoSession s,MediaSession m){a.mediaPlay(media(m));}
            public void onPause(GeckoSession s,MediaSession m){a.mediaPause();}
            public void onStop(GeckoSession s,MediaSession m){a.mediaStop();}
            public void onDeactivated(GeckoSession s,MediaSession m){a.mediaPause();}
        });
        session.setNavigationDelegate(new GeckoSession.NavigationDelegate(){
            public void onLocationChange(GeckoSession s,String uri,List<GeckoSession.PermissionDelegate.ContentPermission> perms,Boolean gesture){a.located(uri);}
            public void onCanGoBack(GeckoSession s,boolean allowed){a.back=allowed;}
            public void onCanGoForward(GeckoSession s,boolean allowed){a.forward=allowed;}
            public GeckoResult<AllowOrDeny> onLoadRequest(GeckoSession s,LoadRequest r){
                if(r.target==TARGET_WINDOW_NEW){
                    if(r.hasUserGesture && Address.web(r.uri))page.post(()->s.loadUri(r.uri));
                    return GeckoResult.fromValue(AllowOrDeny.DENY);
                }
                return null;
            }
        });
        session.setContentDelegate(new GeckoSession.ContentDelegate(){
            public void onTitleChange(GeckoSession s,String title){a.titled(title);}
            public void onFullScreen(GeckoSession s,boolean enabled){a.fullScreen(enabled);}
            public void onCrash(GeckoSession s){a.crashed();}
        });
        session.setProgressDelegate(new GeckoSession.ProgressDelegate(){
            public void onPageStop(GeckoSession s,boolean ok){if(!ok)a.unloaded();}
        });
        session.setPromptDelegate(new GeckoSession.PromptDelegate(){
            @Override public GeckoResult<PromptResponse> onChoicePrompt(GeckoSession s,ChoicePrompt prompt){return choose(prompt);}
        });
        session.open(runtime);page.setSession(session);
        extensions=runtime.getWebExtensionController();
        extensions.setPromptDelegate(new WebExtensionController.PromptDelegate(){
            public GeckoResult<WebExtension.PermissionPromptResponse> onInstallPromptRequest(WebExtension e,String[] permissions,String[] origins,String[] data){
                return GeckoResult.fromValue(new WebExtension.PermissionPromptResponse(busy&&ID.equals(e.id),false,false));
            }
        });
        extensions.setExtensionProcessDelegate(new WebExtensionController.ExtensionProcessDelegate(){
            public void onDisabledProcessSpawning(){failed();}
        });
        busy=true;
        // Both checks run locally and independently. Hold the homepage until both finish.
        loadExtensions();
        extensions.ensureBuiltIn("resource://android/assets/player/","player@cove.browser").accept(ext->{
            if(a.gone())return;
            session.getWebExtensionController().setMessageDelegate(ext,new Lines("coveplayer",true,a.menu),"coveplayer");
            session.getWebExtensionController().setMessageDelegate(ext,new Lines("covemedia",false,a.videos),"covemedia");
            playerReady=true;startupReady();
        },error->{a.message("Lite feeds unavailable.");playerReady=true;startupReady();});
    }
    /** A website's dropdown. */
    private GeckoResult<GeckoSession.PromptDelegate.PromptResponse> choose(GeckoSession.PromptDelegate.ChoicePrompt prompt){
        List<GeckoSession.PromptDelegate.ChoicePrompt.Choice> rows=new ArrayList<>();
        List<String> names=new ArrayList<>();
        flatten(prompt.choices,"",rows,names);
        if(rows.isEmpty()||a.gone())return GeckoResult.fromValue(prompt.dismiss());
        boolean[] on=new boolean[rows.size()],off=new boolean[on.length];
        for(int i=0;i<on.length;i++){on[i]=rows.get(i).selected;off[i]=rows.get(i).disabled;}
        GeckoResult<GeckoSession.PromptDelegate.PromptResponse> result=new GeckoResult<>();
        boolean many=prompt.type==GeckoSession.PromptDelegate.ChoicePrompt.Type.MULTIPLE;
        ChoiceBox.show(a,prompt.title,names.toArray(new String[0]),on,off,many,at->{
            if(at==null){result.complete(prompt.dismiss());return;}
            String[] ids=new String[at.length];
            for(int i=0;i<at.length;i++)ids[i]=rows.get(at[i]).id;
            result.complete(many?prompt.confirm(ids):prompt.confirm(ids[0]));
        });
        return result;
    }
    private static void flatten(GeckoSession.PromptDelegate.ChoicePrompt.Choice[] from,String group,List<GeckoSession.PromptDelegate.ChoicePrompt.Choice> rows,List<String> names){
        for(GeckoSession.PromptDelegate.ChoicePrompt.Choice c:from){
            if(c.items!=null)flatten(c.items,c.label+"  ·  ",rows,names);
            else if(!c.separator){rows.add(c);names.add(group+c.label);}
        }
    }
    private void loadExtensions(){
        if(a.gone())return;
        extensions.list().accept(list->{
            if(a.gone())return;
            WebExtension found=null;
            for(WebExtension e:list)if(ID.equals(e.id)){found=e;break;}
            status(found);extensionReady=true;startupReady();
        },err->failed());
    }
    private void startupReady(){
        if(!playerReady||!extensionReady||a.gone()||a.active)return;
        if(blocker==null&&!a.getPreferences(0).getBoolean("asked",false))options();
        else if(blocker==null||blocker.metaData.enabled)a.startHome();
    }
    private void status(WebExtension e){
        busy=false;blocker=e;
        a.shield.setText(e==null?"uBlock · Install":e.metaData.enabled?"uBlock · On":"uBlock · Off");
    }
    private void failed(){
        busy=false;a.shield.setText("uBlock · Check");
        a.message("Could not verify uBlock Origin. Protection is not confirmed.");
    }
    @Override void options(){
        if(busy){a.message("Checking uBlock Origin…");return;}
        if(blocker!=null){
            Popup.inputs(new AlertDialog.Builder(a).setTitle("uBlock Origin "+blocker.metaData.version)
              .setItems(new String[]{"Open dashboard","Check for extension updates",blocker.metaData.enabled?"Disable blocking":"Enable blocking","Close"},(d,i)->{
                  if(i==0){
                      if(blocker.metaData.enabled && blocker.metaData.baseUrl.startsWith("moz-extension:"))a.open(blocker.metaData.baseUrl+"dashboard.html");
                      else a.message("Enable uBlock Origin first.");
                  }
                  if(i==2){
                      busy=true;
                      int who=WebExtensionController.EnableSource.USER;
                      (blocker.metaData.enabled?extensions.disable(blocker,who):extensions.enable(blocker,who))
                        .accept(e->{status(e);if(a.active&&Address.web(a.url))session.reload();},err->{status(blocker);a.message("Could not change protection");});
                  }
                  if(i==1){
                      busy=true;a.shield.setText("Updating…");
                      extensions.update(blocker).accept(e->{status(e==null?blocker:e);a.message(e==null?"Already up to date":"uBlock Origin updated");},err->{status(blocker);a.message("Update failed");});
                  }
              }).show());return;
        }
        a.getPreferences(0).edit().putBoolean("asked",true).apply();
        Popup.inputs(new AlertDialog.Builder(a).setTitle("Install uBlock Origin?")
          .setMessage("Download Raymond Hill’s signed extension from Mozilla (about 6 MB). It can read and change data on all sites, see tabs and navigation, block requests, change privacy settings and store filter lists. Lists update periodically. Applies only to Cove Browser.")
          .setNegativeButton("Not now",(d,i)->a.startHome()).setOnCancelListener(d->a.startHome()).setPositiveButton("Install",(d,i)->{
              busy=true;a.shield.setText("Installing…");
              extensions.install(XPI).accept(e->{
                  if(e==null||!ID.equals(e.id)){failed();return;}
                  status(e);if(a.active)session.reload();else if(e.metaData.enabled)a.startHome();
              },err->{status(null);a.message("Install failed. Select uBlock to retry.");});
          }).show());
    }
    @Override void load(String url){session.loadUri(url);}
    @Override void reload(){session.reload();}
    @Override void back(){session.goBack();}
    @Override void forward(){session.goForward();}
    @Override void exitFullScreen(){session.exitFullScreen();}
    // Send wheel movement to Gecko's scrolling thread. scrollBy waits for page scripts, which
    // stutters while a site loads or plays video.
    @Override void scroll(float x,float y,float atX,float atY){
        PanZoomController scroller=session.getPanZoomController();
        float unit=scroller.getScrollFactor();
        if(unit<=0)return;
        MotionEvent.PointerProperties id=new MotionEvent.PointerProperties();
        id.id=0;id.toolType=MotionEvent.TOOL_TYPE_MOUSE;
        MotionEvent.PointerCoords at=new MotionEvent.PointerCoords();
        at.x=atX;at.y=atY;
        // Gecko reads a positive horizontal axis as left, the opposite of vertical.
        at.setAxisValue(MotionEvent.AXIS_HSCROLL,-x/unit);at.setAxisValue(MotionEvent.AXIS_VSCROLL,-y/unit);
        long now=SystemClock.uptimeMillis();
        MotionEvent e=MotionEvent.obtain(now,now,MotionEvent.ACTION_SCROLL,1,new MotionEvent.PointerProperties[]{id},
            new MotionEvent.PointerCoords[]{at},0,0,1,1,0,0,InputDevice.SOURCE_MOUSE,0);
        scroller.onMotionEvent(e);e.recycle();
    }
    @Override void click(float x,float y){
        long now=SystemClock.uptimeMillis();
        for(int action:new int[]{MotionEvent.ACTION_DOWN,MotionEvent.ACTION_UP}){
            MotionEvent e=MotionEvent.obtain(now,now,action,x,y,0);
            e.setSource(InputDevice.SOURCE_TOUCHSCREEN);page.onTouchEvent(e);e.recycle();
        }
    }
    @Override void active(boolean on){
        session.setPriorityHint(on?GeckoSession.PRIORITY_HIGH:GeckoSession.PRIORITY_DEFAULT);session.setActive(on);
    }
    @Override String cacheLabel(){return "Clear cached files for this site";}
    @Override void clearCache(String host){
        runtime.getStorageController().clearDataFromHost(host,StorageController.ClearFlags.ALL_CACHES)
            .accept(v->a.message("Cleared cache for "+host),err->a.message("Could not clear cache"));
    }
    @Override String ownPage(String url){return url.startsWith("moz-extension:")?"uBlock Origin settings":null;}
    @Override void close(){
        session.setMediaSessionDelegate(null);session.setPromptDelegate(null);
        extensions.setPromptDelegate(null);extensions.setExtensionProcessDelegate(null);
        page.releaseSession();session.close();
    }
}
