package tv.cove.home;
import android.os.Build;
import android.content.pm.*;
import java.io.File;

final class BrowserPackage {
    static final String ID="tv.cove.player";
    static final String LEGACY="tv.cove.browser";
    static final String CERT="e2f9b380779c3aa333320fcfe16b9e47fcdaecf8c4a4931e53e0962d6441fcc5";
    static PackageInfo installed(PackageManager pm,String name,int flags){
        try{return pm.getPackageInfo(name,flags);}catch(PackageManager.NameNotFoundException absent){return null;}
    }
    static String abi(PackageInfo current){
        if(Build.VERSION.SDK_INT<26)return null;
        String dir=current!=null&&current.applicationInfo!=null?current.applicationInfo.nativeLibraryDir:null;
        String arch=dir==null?"":new File(dir).getName();
        return pick(arch,Build.SUPPORTED_ABIS);
    }
    // Keep an installed 32-bit browser on its existing ABI even on a 64-bit OS.
    static String pick(String arch,String[] supported){
        String first=null;
        for(String a:supported){
            if(!"arm64-v8a".equals(a)&&!"armeabi-v7a".equals(a))continue;
            if(first==null)first=a;
            if(arch.equals(a)||("arm64".equals(arch)&&a.equals("arm64-v8a"))||
                ("arm".equals(arch)&&a.equals("armeabi-v7a")))return a;
        }
        return first;
    }
    /** The version made for Google Play came with 1.13.0. It may not install apps, and the GitHub version always may. */
    static boolean play(PackageManager pm){
        PackageInfo p=installed(pm,ID,PackageManager.GET_PERMISSIONS);
        if(p==null)return false;
        if(p.requestedPermissions!=null)for(String s:p.requestedPermissions)
            if("android.permission.REQUEST_INSTALL_PACKAGES".equals(s))return false;
        try{return !Release.newer("1.13.0",p.versionName);}catch(java.io.IOException unknown){return false;}
    }
    static boolean supported(){return abi(null)!=null;}
}
