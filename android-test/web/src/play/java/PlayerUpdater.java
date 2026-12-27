package tv.cove.browser;

import android.content.Intent;
import android.net.Uri;

/** Google Play updates this version. The button opens its page there. */
final class PlayerUpdater {
    private final BrowserActivity a;
    PlayerUpdater(BrowserActivity activity){a=activity;}
    void check(){
        for(String page:new String[]{"market://details?id=","https://play.google.com/store/apps/details?id="})try{
            a.startActivity(new Intent(Intent.ACTION_VIEW,Uri.parse(page+a.getPackageName())));return;
        }catch(RuntimeException unavailable){}
        a.message("Open Google Play on this TV to check for updates.");
    }
    boolean permissionResult(int request){return false;}
    void resume(){}
    void pause(){}
    void close(){}
}
