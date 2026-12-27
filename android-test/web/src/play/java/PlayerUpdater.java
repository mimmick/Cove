package tv.cove.browser;

import android.content.Intent;
import android.net.Uri;

/** Whoever installed this version updates it: Google Play, whose page the button opens, or Cove TV. */
final class PlayerUpdater {
    private final BrowserActivity a;
    PlayerUpdater(BrowserActivity activity){a=activity;}
    @SuppressWarnings("deprecation")
    void check(){
        String from=null;
        try{from=a.getPackageManager().getInstallerPackageName(a.getPackageName());}catch(IllegalArgumentException unknown){}
        if(!"com.android.vending".equals(from)){a.message("In Cove TV, open Settings and choose Check for updates.");return;}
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
