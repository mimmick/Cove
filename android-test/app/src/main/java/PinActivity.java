package tv.cove.home;

import android.app.Activity;
import android.webkit.*;
import android.view.KeyEvent;
import android.os.Bundle;
import android.content.pm.PackageManager;
import org.json.*;
import java.net.URI;
import java.util.UUID;

public final class PinActivity extends Activity {
    static boolean valid(String value){
        try{
            URI u=new URI(value);
            return value.length()<=4096&&u.getHost()!=null&&u.getRawUserInfo()==null&&u.getPort()<=65535&&
                ("https".equalsIgnoreCase(u.getScheme())||"http".equalsIgnoreCase(u.getScheme()));
        }catch(Exception e){return false;}
    }
    @Override protected void onCreate(Bundle state){
        super.onCreate(state);
        try{
            if(!BrowserPackage.ID.equals(getCallingPackage())||
               getPackageManager().checkSignatures(getPackageName(),BrowserPackage.ID)!=PackageManager.SIGNATURE_MATCH)return;
            String link=getIntent().getStringExtra("url"),label=getIntent().getStringExtra("label");
            if(!valid(link)||label==null||label.trim().isEmpty()||label.length()>256)return;
            title=label.trim();url=link;
            JSONObject current=find(readTiles());
            original=current==null?1863728:current.optLong("design",48);
            view=new WebView(this);
            view.setOnHoverListener(new HoverBridge(view));
            view.getSettings().setJavaScriptEnabled(true);
            view.getSettings().setBlockNetworkLoads(true);
            view.getSettings().setAllowFileAccess(false);
            view.getSettings().setAllowContentAccess(false);
            view.addJavascriptInterface(new Picker(),"Pin");
            view.setWebViewClient(new WebViewClient(){
                @Override public boolean shouldOverrideUrlLoading(WebView v,String url){return true;}
                @Override public void onPageFinished(WebView v,String url){ready=true;}
            });
            setContentView(view);
            view.loadUrl("file:///android_asset/pin.html");
        }catch(Exception ignored){finish();}finally{if(view==null)finish();}
    }
    private WebView view;
    private String title,url;
    private long original;
    private boolean ready;
    private JSONArray readTiles() throws JSONException{
        return new JSONArray(getSharedPreferences("tiles",0).getString("sites","[]"));
    }
    private JSONObject find(JSONArray tiles)throws JSONException{
        for(int i=0;i<tiles.length();i++)if(url.equals(tiles.getJSONObject(i).optString("url")))return tiles.getJSONObject(i);
        return null;
    }
    public final class Picker{
        @JavascriptInterface public String label(){return title;}
        @JavascriptInterface public String design(){return Long.toString(original);}
        @JavascriptInterface public void finishTile(double value){
            long design=(long)value;
            if(value!=design)return;
            runOnUiThread(()->{
                if(isFinishing()||isDestroyed())return;
                if(design>=0&&design<316466533417008L)try{
                    JSONArray tiles=readTiles();
                    JSONObject tile=find(tiles);
                    if(tile==null){
                        tile=new JSONObject().put("id","site:"+UUID.randomUUID()).put("url",url);
                        tiles.put(tile);
                    }
                    tile.put("design",design).put("name",title).put("site",true);
                    getSharedPreferences("tiles",0).edit().putString("sites",tiles.toString()).apply();
                    setResult(RESULT_OK);
                }catch(Exception ignored){}
                finish();
            });
        }
    }
    @Override public boolean dispatchKeyEvent(KeyEvent pressed){
        KeyEvent e=tv.cove.input.PadLayout.event(pressed);
        int k=e.getKeyCode();
        if(k==66||k==96||k==160||k==62)k=23;
        if(k==97||k==111||k==67)k=4;
        if(ready&&(k==4||k>=19&&k<=23)){
            if(e.getAction()==0&&(e.getRepeatCount()==0||k>=19&&k<=22))view.evaluateJavascript(InputHints.prefix(e)+"key("+k+")",null);
            return true;
        }
        // Android would turn the other controller buttons into OK or Back.
        if(KeyEvent.isGamepadButton(k))return true;
        return super.dispatchKeyEvent(e);
    }
    @Override protected void onDestroy(){
        if(view!=null){view.removeJavascriptInterface("Pin");view.destroy();}
        super.onDestroy();
    }
}
