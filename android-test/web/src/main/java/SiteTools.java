package tv.cove.browser;
import android.app.AlertDialog;
import java.util.Locale;
import org.json.JSONObject;
import org.mozilla.geckoview.WebExtension;
import org.mozilla.geckoview.WebExtension.Port;
import org.mozilla.geckoview.StorageController;

final class SiteTools implements WebExtension.MessageDelegate {
 final BrowserActivity a;
 AlertDialog dialog;
 SiteTools(BrowserActivity owner){a=owner;}
 String host(String url){return Address.web(url)?android.net.Uri.parse(url).getHost().toLowerCase(Locale.ROOT):"";}
 boolean lite(String h){return a.getPreferences(0).getBoolean("lite."+h,true);}
 public void onConnect(Port p){
    if(p.sender.session!=a.session||!p.sender.isTopLevel()||!"coveplayer".equals(p.name)){p.disconnect();return;}
    try{p.postMessage(new JSONObject().put("op",lite(host(p.sender.url))?"lite":"off"));}
    catch(Exception e){p.disconnect();}
 }
 void cancel(){if(dialog!=null)dialog.dismiss();dialog=null;}
 void open(){
    final String link=a.url;
    String h=host(link);
    if(h==null||h.isEmpty()){a.message("Open a website first.");return;}
    dialog=new AlertDialog.Builder(a).setTitle(h).setItems(new String[]{
        "Lite feeds  ·  "+(lite(h)?"On":"Off"),"Clear cached files for this site","Set as My List source",
        a.strip.buttonsShown()?"Hide subtitle buttons":"Show subtitle buttons",
        a.strip.live?"Turn off live subtitles":"Turn on live subtitles","Subtitle settings"},(d,i)->{
        if(i==3){a.strip.flipButtons();return;}
        if(i==4){a.strip.toggle();return;}
        if(i==5){a.strip.options();return;}
        if(i==2){a.saveSource(link);return;}
        if(i==0){
            a.getPreferences(0).edit().putBoolean("lite."+h,!lite(h)).apply();
            a.message("Reload to apply to this site.");
        }else a.runtime.getStorageController().clearDataFromHost(h,StorageController.ClearFlags.ALL_CACHES)
            .accept(v->a.message("Cleared cache for "+h),err->a.message("Could not clear cache"));
    }).show();
 }
}
