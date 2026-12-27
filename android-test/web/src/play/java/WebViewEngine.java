package tv.cove.browser;

import android.annotation.SuppressLint;
import android.graphics.*;
import android.os.*;
import android.view.*;
import android.webkit.*;
import android.widget.FrameLayout;
import androidx.webkit.*;
import java.io.*;
import java.util.*;
import org.json.*;

/** Android's own web engine, with Cove's ad blocker and the same page scripts as the GitHub version. */
final class WebViewEngine extends Engine {
    private final Shield shield;
    private final String bridge=name(),wire=name();
    private final Map<String,PageLine> lines=new HashMap<>();
    private final List<WebView> popups=new ArrayList<>();
    private Holder holder;
    private WebView web;
    private View video;
    private WebChromeClient.CustomViewCallback leave;
    // Asked for from WebView's own threads.
    private volatile String top="";
    // The site that was last pressed. It may start its next video by itself, but the next site may not.
    private volatile String pressed="";
    private String warned="";
    private boolean closed,resume,pinch;
    WebViewEngine(BrowserActivity owner){super(owner);shield=Shield.get(owner);shield.prepare(()->{});}
    private static String name(){return "c"+UUID.randomUUID().toString().replace("-","").substring(0,14);}

    /** Holds the page and, in full screen, the video in front of it. */
    private final class Holder extends FrameLayout {
        Holder(){super(a);}
        @Override public boolean onCheckIsTextEditor(){return web!=null&&video==null&&web.onCheckIsTextEditor();}
        @Override protected boolean onRequestFocusInDescendants(int direction,Rect from){
            View front=front();return front!=null&&front.requestFocus(direction,from);
        }
    }
    private View front(){return video!=null?video:web;}
    @Override View view(){
        holder=new Holder();
        try{web=new WebView(a);holder.addView(web,-1,-1);}
        catch(RuntimeException missing){android.util.Log.e("CovePlayer","No WebView",missing);}
        return holder;
    }
    @SuppressLint({"SetJavaScriptEnabled","AddJavascriptInterface"})
    @Override void start(){
        if(web==null){a.message("Turn on or update Android System WebView in Google Play, then reopen Cove Player.");return;}
        web.setBackgroundColor(0xff101e32);
        WebSettings s=web.getSettings();
        s.setJavaScriptEnabled(true);s.setDomStorageEnabled(true);
        s.setUseWideViewPort(true);s.setLoadWithOverviewMode(true);
        s.setDisplayZoomControls(false);
        s.setMixedContentMode(WebSettings.MIXED_CONTENT_COMPATIBILITY_MODE);
        s.setAllowFileAccess(false);s.setAllowContentAccess(false);s.setGeolocationEnabled(false);
        // New windows open in this page after a press, and never without one.
        s.setSupportMultipleWindows(true);s.setJavaScriptCanOpenWindowsAutomatically(false);
        // session.js decides which videos may start by themselves.
        s.setMediaPlaybackRequiresUserGesture(false);
        browserName(s);
        // Embedded players need their own cookies.
        CookieManager.getInstance().setAcceptThirdPartyCookies(web,true);
        if(WebViewFeature.isFeatureSupported(WebViewFeature.WEB_MESSAGE_LISTENER)&&WebViewFeature.isFeatureSupported(WebViewFeature.DOCUMENT_START_SCRIPT)){
            Set<String> everywhere=Collections.singleton("*");
            web.addJavascriptInterface(new Bridge(),bridge);
            WebViewCompat.addWebMessageListener(web,wire,everywhere,(view,message,origin,main,reply)->heard(message.getData(),main,reply));
            WebViewCompat.addDocumentStartJavaScript(web,scripts(),everywhere);
        }else a.message("Update Android System WebView in Google Play. Ads and episodes are not handled fully without it.");
        web.setWebViewClient(new Client());web.setWebChromeClient(new Chrome());
        if(ServiceWorkerController.getInstance()!=null)ServiceWorkerController.getInstance().setServiceWorkerClient(new ServiceWorkerClient(){
            @Override public WebResourceResponse shouldInterceptRequest(WebResourceRequest r){return shield.answer(r,top);}
        });
        shield.prepare(()->{
            if(closed||a.gone())return;
            shield.paint(a);
            if(!shield.usable())a.message("Could not start the ad blocker. Protection is not confirmed.");
            shield.ask(a,()->{if(!closed&&!a.gone()&&!a.active)a.startHome();});
            holder.postDelayed(()->{if(!closed)shield.refresh();},20000);
        });
    }
    /** Sites turn away apps that show a web page inside them. This is a browser, so it gives the name of its engine. */
    private void browserName(WebSettings s){
        s.setUserAgentString(s.getUserAgentString().replace("; wv)",")").replace("Version/4.0 ",""));
        if(WebViewFeature.isFeatureSupported(WebViewFeature.USER_AGENT_METADATA)){
            UserAgentMetadata now=WebSettingsCompat.getUserAgentMetadata(s);
            List<UserAgentMetadata.BrandVersion> brands=new ArrayList<>(now.getBrandVersionList());
            brands.removeIf(b->b.getBrand().contains("WebView"));
            if(!brands.isEmpty())WebSettingsCompat.setUserAgentMetadata(s,new UserAgentMetadata.Builder(now).setBrandVersionList(brands).build());
        }
        // Do not tell every site which app this is.
        if(WebViewFeature.isFeatureSupported(WebViewFeature.REQUESTED_WITH_HEADER_ALLOW_LIST))
            WebSettingsCompat.setRequestedWithHeaderOriginAllowList(s,Collections.emptySet());
    }
    private String asset(String file){
        try(InputStream in=a.getAssets().open(file)){
            ByteArrayOutputStream out=new ByteArrayOutputStream();byte[] part=new byte[8192];
            for(int n;(n=in.read(part))>0;)out.write(part,0,n);
            return out.toString("UTF-8")+"\n";
        }catch(IOException missing){throw new IllegalStateException(file,missing);}
    }
    /** One script for every frame, in the order the GitHub version runs them. */
    private String scripts(){
        return "(()=>{const SHIELD='"+bridge+"',LINE='"+wire+"';if(!window[LINE])return;\n"
            +asset("page/bridge.js")+asset("page/shield.js")+asset("page/session.js")
            +asset("player/clues.js")+asset("player/media.js")
            +"if(window===top&&/^https?:/.test(location.protocol)){\n"+asset("player/feed.js")+asset("player/player.js")+"}})();";
    }

    private final class Bridge {
        @JavascriptInterface public String page(String url){return shield.page(url,top.isEmpty()?url:top);}
        @JavascriptInterface public boolean pressed(){return !pressed.isEmpty()&&pressed.equals(Shield.host(top));}
        @JavascriptInterface public String named(String query){return shield.named(query);}
    }
    private final class PageLine implements Line {
        final String id;
        final Listener listener;
        JavaScriptReplyProxy reply;
        PageLine(String id,Listener listener,JavaScriptReplyProxy reply){this.id=id;this.listener=listener;this.reply=reply;}
        @SuppressLint("RequiresFeature")
        @Override public void send(JSONObject message){
            if(lines.get(id)!=this)throw new IllegalStateException("Closed");
            // A press on Play, whichever button it was.
            if(message.optString("op").matches("play|toggle"))pressed=Shield.host(top);
            try{reply.postMessage(new JSONObject().put("id",id).put("m",message).toString());}catch(JSONException impossible){}
        }
        @Override public void close(){lines.remove(id);}
    }
    private void heard(String text,boolean main,JavaScriptReplyProxy reply){
        if(closed||text==null)return;
        try{
            JSONObject m=new JSONObject(text);
            String id=m.getString("id");
            PageLine line=lines.get(id);
            if(m.has("name")){
                String name=m.getString("name");
                Listener to=name.equals("coveplayer")&&main?a.menu:name.equals("covemedia")?a.videos:name.equals("covesession")?new Session():null;
                if(to==null||line!=null)return;
                // Every page opens this line first, so whatever is still open belongs to the page before it.
                if(name.equals("coveplayer"))hangUp();
                line=new PageLine(id,to,reply);lines.put(id,line);to.opened(line,m.optString("url"));
            }else if(line==null)return;
            else if(m.optBoolean("bye")){lines.remove(id);line.listener.closed(line);}
            else{line.reply=reply;line.listener.heard(line,m.getJSONObject("m"));}
        }catch(JSONException notOurs){}
    }
    private void hangUp(){
        List<PageLine> old=new ArrayList<>(lines.values());lines.clear();
        for(PageLine l:old)l.listener.closed(l);
    }
    /** What one frame plays, from session.js. */
    private final class Session implements Listener,Media {
        private Line line;
        private boolean on;
        private android.app.AlertDialog list;
        public void opened(Line l,String url){line=l;}
        public void heard(Line l,JSONObject m){
            switch(m.optString("t")){
                case "play":on=true;a.mediaPlay(this);break;
                case "pause":if(a.activeMedia==this)a.mediaPause();break;
                case "stop":on=false;if(a.activeMedia==this)a.mediaStop();break;
                case "name":a.mediaNamed(m.optString("title"),m.optString("album"));break;
                case "position":if(a.activeMedia==this)a.mediaPosition(m.optDouble("p",-1),m.optDouble("d",0),m.optDouble("r",1));break;
                case "choice":choose(m);break;
            }
        }
        public void closed(Line l){
            on=false;if(a.activeMedia==this)a.mediaPause();
            if(list!=null)list.dismiss();
        }
        private void choose(JSONObject m){
            JSONArray rows=m.optJSONArray("options");
            if(rows==null||rows.length()==0||list!=null||a.gone())return;
            String[] names=new String[rows.length()];boolean[] picked=new boolean[names.length],off=new boolean[names.length];
            for(int i=0;i<names.length;i++){JSONObject r=rows.optJSONObject(i);names[i]=r.optString("text");picked[i]=r.optBoolean("on");off[i]=r.optBoolean("off");}
            list=ChoiceBox.show(a,m.optString("title"),names,picked,off,m.optBoolean("multiple"),at->{
                list=null;
                if(at!=null)try{line.send(new JSONObject().put("op","chosen").put("at",new JSONArray(at)));}catch(JSONException|IllegalStateException gone){}
            });
        }
        private void tell(String op){try{line.send(new JSONObject().put("op",op));}catch(JSONException|IllegalStateException gone){on=false;}}
        public boolean isActive(){return on;}
        public void play(){tell("play");}
        public void pause(){tell("pause");}
        public void seekForward(){tell("forward");}
        public void seekBackward(){tell("back");}
        public void nextTrack(){tell("next");}
        public void previousTrack(){tell("previous");}
    }

    private final class Client extends WebViewClient {
        @Override public WebResourceResponse shouldInterceptRequest(WebView v,WebResourceRequest r){
            if(r.isForMainFrame())top=r.getUrl().toString();
            return shield.answer(r,top);
        }
        @Override public boolean shouldOverrideUrlLoading(WebView v,WebResourceRequest r){
            String url=r.getUrl().toString();
            if(url.startsWith(Shield.GO)&&r.isForMainFrame()){
                // Only the button on Cove's own warning can do this.
                if(!warned.isEmpty()){String to=warned;warned="";shield.pass(to);v.loadUrl(to);}
                return true;
            }
            // Leave links that open other apps alone, as the GitHub version does.
            return !url.startsWith("http:")&&!url.startsWith("https:")&&!url.startsWith("about:")&&!url.startsWith("data:")&&!url.startsWith("blob:");
        }
        @Override public void doUpdateVisitedHistory(WebView v,String url,boolean again){
            if(closed)return;
            if(url.startsWith("http"))top=url;
            a.back=a.active&&v.canGoBack();a.forward=v.canGoForward();
            a.located(url);
        }
        @Override public void onPageFinished(WebView v,String url){
            if(!closed){a.back=a.active&&v.canGoBack();a.forward=v.canGoForward();}
        }
        @Override public void onReceivedError(WebView v,WebResourceRequest r,WebResourceError e){if(r.isForMainFrame()&&!closed)a.unloaded();}
        @Override public boolean onRenderProcessGone(WebView v,RenderProcessGoneDetail d){
            if(!closed)a.crashed();
            return true;
        }
    }
    private final class Chrome extends WebChromeClient {
        @Override public void onReceivedTitle(WebView v,String title){
            if(closed)return;
            // The warning page has this name and the address it stands in for.
            warned="Page blocked".equals(title)&&Address.web(v.getUrl())?v.getUrl():"";
            a.titled(title);
        }
        @Override public void onShowCustomView(View view,CustomViewCallback callback){
            if(video!=null){callback.onCustomViewHidden();return;}
            video=view;leave=callback;view.setBackgroundColor(Color.BLACK);
            holder.addView(view,-1,-1);a.fullScreen(true);
        }
        @Override public void onHideCustomView(){
            if(video==null)return;
            holder.removeView(video);video=null;leave=null;
            if(!closed)a.fullScreen(false);
        }
        // WebView would show a gray play button for a moment before each video.
        @Override public Bitmap getDefaultVideoPoster(){return Bitmap.createBitmap(1,1,Bitmap.Config.ARGB_8888);}
        @Override public boolean onCreateWindow(WebView v,boolean dialog,boolean gesture,Message result){
            if(!gesture||closed)return false;
            // A window without a view of its own, only to learn which page it wants.
            WebView window=new WebView(a);popups.add(window);
            window.setWebViewClient(new WebViewClient(){
                @Override public boolean shouldOverrideUrlLoading(WebView w,WebResourceRequest r){
                    String url=r.getUrl().toString(),from=a.url;
                    if(url.startsWith("about:"))return false;
                    end(w);
                    if(Address.web(url)&&!closed)Shield.run(()->shield.popup(url,from),blocked->{if(!blocked&&!closed)web.loadUrl(url);});
                    return true;
                }
            });
            ((WebView.WebViewTransport)result.obj).setWebView(window);result.sendToTarget();
            holder.postDelayed(()->end(window),10000);
            return true;
        }
        // The GitHub version answers these the same way: quietly, with no.
        @Override public boolean onJsAlert(WebView v,String url,String text,JsResult r){r.cancel();return true;}
        @Override public boolean onJsConfirm(WebView v,String url,String text,JsResult r){r.cancel();return true;}
        @Override public boolean onJsPrompt(WebView v,String url,String text,String value,JsPromptResult r){r.cancel();return true;}
        @Override public boolean onJsBeforeUnload(WebView v,String url,String text,JsResult r){r.confirm();return true;}
    }
    private void end(WebView window){
        if(popups.remove(window))holder.post(window::destroy);
    }

    @Override void load(String url){
        if(web==null)return;
        if(url.startsWith("about:")){hangUp();top="";}
        web.loadUrl(url);
    }
    @Override void reload(){if(web!=null)web.reload();}
    @Override void back(){if(web.canGoBack())web.goBack();}
    @Override void forward(){if(web.canGoForward())web.goForward();}
    @Override void exitFullScreen(){if(leave!=null)leave.onCustomViewHidden();}
    private float unit(boolean down){
        ViewConfiguration c=ViewConfiguration.get(a);
        return down?c.getScaledVerticalScrollFactor():c.getScaledHorizontalScrollFactor();
    }
    // A wheel event goes to WebView's own scrolling thread, which a busy page does not hold up.
    @Override void scroll(float x,float y,float atX,float atY){
        View to=front();
        if(to==null)return;
        MotionEvent.PointerProperties id=new MotionEvent.PointerProperties();
        id.id=0;id.toolType=MotionEvent.TOOL_TYPE_MOUSE;
        MotionEvent.PointerCoords at=new MotionEvent.PointerCoords();
        at.x=atX;at.y=atY;
        at.setAxisValue(MotionEvent.AXIS_HSCROLL,x/unit(false));at.setAxisValue(MotionEvent.AXIS_VSCROLL,-y/unit(true));
        long now=SystemClock.uptimeMillis();
        MotionEvent e=MotionEvent.obtain(now,now,MotionEvent.ACTION_SCROLL,1,new MotionEvent.PointerProperties[]{id},
            new MotionEvent.PointerCoords[]{at},0,0,1,1,0,0,InputDevice.SOURCE_MOUSE,0);
        to.dispatchGenericMotionEvent(e);e.recycle();
    }
    // Pinching to zoom also makes WebView wait for a second tap. Only a finger needs it.
    private void pinch(boolean on){
        if(web==null)return;
        pressed=Shield.host(top);
        if(pinch!=on){pinch=on;web.getSettings().setBuiltInZoomControls(on);}
    }
    @Override void finger(){pinch(true);}
    @Override void click(float x,float y){
        View to=front();
        if(to==null)return;
        pinch(false);
        long now=SystemClock.uptimeMillis();
        for(int action:new int[]{MotionEvent.ACTION_DOWN,MotionEvent.ACTION_UP}){
            MotionEvent e=MotionEvent.obtain(now,now,action,x,y,0);
            e.setSource(InputDevice.SOURCE_TOUCHSCREEN);to.dispatchTouchEvent(e);e.recycle();
        }
    }
    /** WebView keeps playing in the background, so pause here and go on when the person returns. */
    @Override void active(boolean on){
        if(web==null)return;
        if(on){
            web.onResume();
            if(resume){resume=false;play(true);}
        }else{
            resume=a.playing;
            if(resume)play(false);
            web.onPause();CookieManager.getInstance().flush();
        }
    }
    private void play(boolean on){
        if(a.activeMedia!=null&&a.activeMedia.isActive()){if(on)a.activeMedia.play();else a.activeMedia.pause();}
        else a.videos.command(on?"play":"pause");
    }
    @Override void options(){shield.options(a);}
    // WebView can only empty its cache as a whole.
    @Override String cacheLabel(){return "Clear cached files for all sites";}
    @Override void clearCache(String host){web.clearCache(true);a.message("Cleared cached files");}
    @Override void close(){
        closed=true;lines.clear();
        for(WebView w:new ArrayList<>(popups))w.destroy();
        popups.clear();
        if(web==null)return;
        web.stopLoading();holder.removeAllViews();web.destroy();
    }
}
