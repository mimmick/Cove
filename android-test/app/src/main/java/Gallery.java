package tv.cove.home;

import android.content.*;
import android.database.Cursor;
import android.net.Uri;
import android.provider.MediaStore;
import android.webkit.*;
import android.widget.FrameLayout;
import java.io.*;
import java.util.*;
import org.json.*;

final class Gallery extends FrameLayout {
    static final String[] SOURCES={"Featured (occasional downloads)","Offline gallery","Landscapes","Space","Fine art","My photos","Classic Chromecast (online)"};
    static final String[] CLOCKS={"Device time","12 hour","24 hour","Hidden"};
    static final int[] IDLE={0,30,60,120,180,300,600,900};
    static final int[] SPEED={10,30,60,120,300,600};
    static final String[] UNITS={"Off","°F","°C","°F and °C"};
    static final String ORIGIN="https://cove.invalid/";
    final WebView view;
    final SharedPreferences p;
    private volatile boolean closed;
    private final Map<String,Uri> photos=new java.util.concurrent.ConcurrentHashMap<>();
    static SharedPreferences prefs(Context c){
        return c.getSharedPreferences("gallery",0);
    }
    static String permission(){return android.os.Build.VERSION.SDK_INT>=33?"android.permission.READ_MEDIA_IMAGES":"android.permission.READ_EXTERNAL_STORAGE";}
    Gallery(Context context){
        super(context);
        p=prefs(context);
        final int mode=p.getInt("mode",0);
        final boolean onlinePhotos=mode==0||mode==6;
        final boolean onlineWeather=p.getInt("units",1)>0&&!p.getString("city","").isEmpty();
        setBackgroundColor(0xff050609);
        view=new WebView(context);view.setBackgroundColor(0xff050609);
        WebSettings s=view.getSettings();s.setJavaScriptEnabled(true);s.setDomStorageEnabled(true);s.setAllowFileAccess(false);s.setAllowContentAccess(false);
        s.setMediaPlaybackRequiresUserGesture(true);s.setCacheMode(WebSettings.LOAD_DEFAULT);
        view.setWebViewClient(new WebViewClient(){
            @Override public boolean shouldOverrideUrlLoading(WebView v,String url){return true;}
            @Override public boolean shouldOverrideUrlLoading(WebView v,WebResourceRequest r){return true;}
            @Override public WebResourceResponse shouldInterceptRequest(WebView v,WebResourceRequest req){
                Uri u=req.getUrl();String host=u.getHost(),path=u.getPath();
                if("https".equals(u.getScheme())&&host!=null&&path!=null&&!closed){
                    if(onlinePhotos&&host.matches("lh[3-6][.]googleusercontent[.]com")){
                        try{
                            InputStream photo=PhotoCache.open(context.getCacheDir(),u.toString(),(url,out)->{
                                if(closed)throw new IOException("Gallery closed");
                                PhotoCache.download(url,out);
                            });
                            return response("image/jpeg",photo);
                        }catch(Exception e){return response("text/plain",new ByteArrayInputStream(new byte[0]));}
                    }
                    if(onlineWeather&&host.equals("api.open-meteo.com")&&path.equals("/v1/forecast"))return null;
                    if(host.equals("cove.invalid"))try{
                        if(path.equals("/photos"))return response("application/json",new ByteArrayInputStream(local().toString().getBytes("UTF-8")));
                        if(photos.containsKey(path)){
                            Uri file=photos.get(path);
                            return response(getContext().getContentResolver().getType(file),getContext().getContentResolver().openInputStream(file));
                        }
                        if(path.matches("/art/[a-z]+[.]jpg")||path.equals("/saver.html")||path.equals("/backgrounds.json")){
                            String mime=path.endsWith("html")?"text/html":path.endsWith("json")?"application/json":"image/jpeg";
                            return response(mime,getContext().getAssets().open(path.substring(1)));
                        }
                    }catch(Exception ignored){}
                }
                return response("text/plain",new ByteArrayInputStream(new byte[0]));
            }
            @Override public void onPageFinished(WebView v,String url){
                if(closed||!url.equals(ORIGIN+"saver.html"))return;
                try{
                    int clock=p.getInt("clock",0);
                    JSONObject o=new JSONObject().put("mode",p.getInt("mode",0)).put("clock",clock)
                        .put("use24",clock==2||(clock==0&&android.text.format.DateFormat.is24HourFormat(context)))
                        .put("date",p.getBoolean("date",true)).put("credit",p.getBoolean("credit",true))
                        .put("fit",p.getBoolean("fit",false)).put("seconds",SPEED[p.getInt("speed",2)])
                        .put("units",p.getInt("units",1)).put("city",p.getString("city",""))
                        .put("lat",p.getFloat("lat",0)).put("lon",p.getFloat("lon",0));
                    v.evaluateJavascript("init("+o.toString()+")",null);
                    removeCallbacks(status);status.run();
                }catch(Exception ignored){}
            }
        });
        addView(view,new LayoutParams(-1,-1));
        view.loadUrl(ORIGIN+"saver.html");
    }
    private WebResourceResponse response(String type,InputStream data){
        return new WebResourceResponse(type,type!=null&&type.startsWith("image/")?null:"UTF-8",data);
    }
    private JSONArray local()throws Exception{
        JSONArray out=new JSONArray();Context c=getContext();
        if(p.getInt("mode",0)!=5||c.checkSelfPermission(permission())!=0)return out;
        Uri root=MediaStore.Images.Media.EXTERNAL_CONTENT_URI;
        String album=p.getString("album","");
        try(Cursor cur=c.getContentResolver().query(root,new String[]{"_id","_display_name","bucket_display_name","width","height"},null,null,"date_added DESC")){
            while(cur!=null&&!closed&&cur.moveToNext()&&out.length()<2000){
                if(!album.isEmpty()&&!album.equals(cur.getString(2)))continue;
                if(cur.getInt(3)>0&&cur.getInt(4)>=cur.getInt(3))continue;
                String key="/photo/"+out.length();
                photos.put(key,ContentUris.withAppendedId(root,cur.getLong(0)));
                out.put(new JSONObject().put("url",key).put("author",p.getBoolean("names",false)?cur.getString(1):""));
            }
        }
        return out;
    }
    private final Runnable status=new Runnable(){
        public void run(){
            if(closed)return;
            String name="";int bars=-1;
            try{
                Context c=getContext().getApplicationContext();
                android.net.ConnectivityManager cm=c.getSystemService(android.net.ConnectivityManager.class);
                android.net.NetworkCapabilities cap=cm.getNetworkCapabilities(cm.getActiveNetwork());
                if(cap==null)name="Offline";
                else if(cap.hasTransport(android.net.NetworkCapabilities.TRANSPORT_ETHERNET))name="Ethernet";
                else if(cap.hasTransport(android.net.NetworkCapabilities.TRANSPORT_WIFI)){
                    name="Wi-Fi";
                    android.net.wifi.WifiInfo info=c.getSystemService(android.net.wifi.WifiManager.class).getConnectionInfo();
                    if(info!=null){
                        int r=info.getRssi();
                        if(r>-127&&r<=0)bars=1+android.net.wifi.WifiManager.calculateSignalLevel(r,4);
                        String ssid=info.getSSID();
                        if(ssid!=null&&ssid.length()>1&&ssid.startsWith("\"")&&ssid.endsWith("\""))ssid=ssid.substring(1,ssid.length()-1);
                        if(p.getBoolean("ssid",false)&&ssid!=null&&!ssid.isEmpty()&&!ssid.equalsIgnoreCase("<unknown ssid>"))name=ssid;
                    }
                }
            }catch(Exception ignored){}
            view.evaluateJavascript("network("+JSONObject.quote(name)+","+bars+")",null);
            postDelayed(this,30000);
        }
    };
    static final int LEAVE=-1;
    /** The gallery command for a key: 21 last photo, 22 next photo, 85 pause, or 0. */
    static int key(int k){
        switch(k){
            case 21:case 88:case 89:case 92:case 102:return 21;
            case 22:case 87:case 90:case 93:case 103:return 22;
            case 62:case 79:case 85:case 86:case 99:case 126:case 127:return 85;
            default:return 0;
        }
    }
    private float downX,downY;
    private boolean down,second;
    /** A swipe changes the photo, a long press or right-click pauses, and a tap or click leaves. */
    int touch(android.view.MotionEvent e){
        if(e.getActionMasked()==android.view.MotionEvent.ACTION_DOWN){
            down=true;downX=e.getX();downY=e.getY();
            second=(e.getButtonState()&android.view.MotionEvent.BUTTON_SECONDARY)!=0;
        }else if(e.getActionMasked()==android.view.MotionEvent.ACTION_CANCEL)down=false;
        if(e.getActionMasked()!=android.view.MotionEvent.ACTION_UP||!down)return 0;
        down=false;
        float x=e.getX()-downX,y=e.getY()-downY,far=48*getResources().getDisplayMetrics().density;
        if(Math.abs(x)>=far&&Math.abs(x)>Math.abs(y))return x<0?22:21;
        return second||e.getEventTime()-e.getDownTime()>=550?85:LEAVE;
    }
    void control(int code){if(!closed)view.evaluateJavascript("control("+code+")",null);}
    void close(){closed=true;removeCallbacks(status);view.stopLoading();removeView(view);view.destroy();photos.clear();}
}
