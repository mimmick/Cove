package tv.cove.browser;
import tv.cove.input.Popup;
import android.app.AlertDialog;
import java.util.Locale;
import java.io.*;
import android.widget.*;
import org.json.JSONObject;

final class SiteTools implements Engine.Listener {
 final BrowserActivity a;
 AlertDialog dialog;
 private Engine.Line top;
 SiteTools(BrowserActivity owner){a=owner;}
 String host(String url){return Address.web(url)?android.net.Uri.parse(url).getHost().toLowerCase(Locale.ROOT):"";}
 boolean lite(String h){return a.getPreferences(0).getBoolean("lite."+h,true);}
 @Override public void opened(Engine.Line p,String url){
    top=p;
    try{p.send(new JSONObject().put("op",lite(host(url))?"lite":"off"));}
    catch(Exception e){p.close();}
 }
 @Override public void heard(Engine.Line p,JSONObject message){
    if(p==top&&!a.isDestroyed())a.check.heard(message.optJSONArray("clues"),false);
 }
 @Override public void closed(Engine.Line p){if(p==top)top=null;}
 /** Asks the page for the labels that describe what is playing. */
 boolean clues(){
    if(top==null)return false;
    try{top.send(new JSONObject().put("op","clues"));return true;}catch(Exception closed){return false;}
 }
 void cancel(){if(dialog!=null)dialog.dismiss();dialog=null;}
 void open(){
    final String link=a.url;
    String h=host(link);
    if(h.isEmpty()){
        dialog=Popup.inputs(new AlertDialog.Builder(a).setTitle("Cove Player").setMessage("Open a website first to see its options.")
            .setPositiveButton("Close",null).setNeutralButton("About",(d,i)->about()).setNegativeButton("Night light",(d,i)->a.night.open()).show());return;
    }
    dialog=Popup.grid(a,h,new String[]{
        "Lite feeds  ·  "+(lite(h)?"On":"Off"),a.engine.cacheLabel(),"Set as My List source","About Cove Player","Night light"},-1,"Close",(d,i)->{

        if(i==4){a.night.open();return;}
        if(i==3){about();return;}
        if(i==2){a.saveSource(link);return;}
        if(i==0){
            a.getPreferences(0).edit().putBoolean("lite."+h,!lite(h)).apply();
            a.message("Reload to apply to this site.");
        }else a.engine.clearCache(h);
    },null);
 }
 /** The licenses and privacy notes that ship with the app. */
 private void about(){
    TextView text=new TextView(a);text.setTextSize(15);text.setTextColor(0xffd3dfef);text.setPadding(a.dp(24),a.dp(8),a.dp(24),a.dp(8));
    StringBuilder all=new StringBuilder();
    for(String file:new String[]{"PRIVACY.txt","NOTICE.txt"})try(InputStream in=a.getAssets().open(file)){
        ByteArrayOutputStream bytes=new ByteArrayOutputStream();byte[] part=new byte[8192];
        for(int n;(n=in.read(part))>0;)bytes.write(part,0,n);
        all.append(bytes.toString("UTF-8").trim()).append("\n\n");
    }catch(IOException missing){}
    text.setText(all);
    // The arrows scroll the text, and Back or Close leaves it.
    ScrollView scroll=new ScrollView(a);scroll.addView(text);scroll.setFocusable(true);
    String version="";
    try{version=" "+a.getPackageManager().getPackageInfo(a.getPackageName(),0).versionName;}catch(android.content.pm.PackageManager.NameNotFoundException impossible){}
    dialog=Popup.inputs(new AlertDialog.Builder(a).setTitle("Cove Player"+version+" · "+Edition.NAME).setView(scroll).setPositiveButton("Close",null).show());
    scroll.requestFocus();
 }
}
