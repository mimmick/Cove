package tv.cove.home;

import android.accessibilityservice.AccessibilityService;
import android.content.*;
import android.os.*;
import android.view.accessibility.AccessibilityEvent;

public final class HomeService extends AccessibilityService {
    private boolean registered;
    private WakePolicy policy=new WakePolicy();
    private int retries;
    private boolean boot;
    private boolean enabled(){return getSharedPreferences("home",0).getBoolean("wake",true);}
    private boolean interactive(){return getSystemService(PowerManager.class).isInteractive();}
    private final Handler handler=new Handler(Looper.getMainLooper());
    private final Runnable wake=new Runnable(){
        public void run(){
            if(!active||policy.dreaming()||(!boot&&!enabled()))return;
            if(!interactive()){
                if(retries-->0)handler.postDelayed(this,250);
                return;
            }
            showHome();
        }
    };
    static volatile boolean active;
    private final BroadcastReceiver screen=new BroadcastReceiver(){
        public void onReceive(Context c,Intent i){
            String action=i.getAction();
            WakePolicy.Event event;
            if(Intent.ACTION_DREAMING_STARTED.equals(action))event=WakePolicy.Event.START;
            else if(Intent.ACTION_DREAMING_STOPPED.equals(action))event=WakePolicy.Event.STOP;
            else if(Intent.ACTION_SCREEN_OFF.equals(action))event=WakePolicy.Event.OFF;
            else if(Intent.ACTION_SCREEN_ON.equals(action))event=WakePolicy.Event.ON;
            else if(Intent.ACTION_BOOT_COMPLETED.equals(action))event=WakePolicy.Event.BOOT;
            else return;
            handler.removeCallbacks(wake);
            boot=event==WakePolicy.Event.BOOT;
            boolean schedule=policy.schedule(event,enabled());
            android.util.Log.i("CoveHome",event+" return scheduled="+schedule);
            if(schedule){retries=6;handler.postDelayed(wake,450);}
        }
    };
    @Override protected void onServiceConnected(){
        super.onServiceConnected();
        active=true;
        if(!registered){
            IntentFilter f=new IntentFilter(Intent.ACTION_SCREEN_ON);
            f.addAction(Intent.ACTION_BOOT_COMPLETED);f.addAction(Intent.ACTION_SCREEN_OFF);
            f.addAction(Intent.ACTION_DREAMING_STARTED);f.addAction(Intent.ACTION_DREAMING_STOPPED);
            if(Build.VERSION.SDK_INT>=33)registerReceiver(screen,f,Context.RECEIVER_NOT_EXPORTED);
            else registerReceiver(screen,f);
            registered=true;
        }
    }
    private void showHome(){
        if(policy.dreaming()||!active||!interactive())return;
        handler.removeCallbacks(wake);
        try{
            startActivity(new Intent(this,MainActivity.class).setAction(Intent.ACTION_MAIN)
                .addCategory(Intent.CATEGORY_HOME).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_CLEAR_TOP));
        }catch(RuntimeException e){android.util.Log.w("CoveHome","Home launch failed",e);}
    }
    @Override public void onAccessibilityEvent(AccessibilityEvent e){
        if(e.getEventType()!=AccessibilityEvent.TYPE_WINDOW_STATE_CHANGED)return;
        String pkg=String.valueOf(e.getPackageName()),cls=String.valueOf(e.getClassName());
        // This runs for every window on the TV. Leave before any package lookup.
        if(!pkg.equals("com.google.android.apps.tv.launcherx")&&!pkg.equals("com.google.android.tvlauncher")&&
            !pkg.equals("com.google.android.leanbacklauncher"))return;
        boolean homeClass=cls.startsWith(pkg+".") && (cls.endsWith("MainActivity")||cls.endsWith("HomeActivity")||cls.endsWith("LauncherActivity"));
        if(!homeClass){
            android.content.pm.ResolveInfo home=getPackageManager().resolveActivity(new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_HOME).setPackage(pkg),android.content.pm.PackageManager.MATCH_DEFAULT_ONLY);
            if(home==null||home.activityInfo==null||!cls.equals(home.activityInfo.name))return;
        }
        showHome();
    }
    @Override public void onInterrupt(){}
    @Override public boolean onUnbind(Intent i){
        active=false;
        handler.removeCallbacks(wake);policy=new WakePolicy();
        if(registered){unregisterReceiver(screen);registered=false;}
        return super.onUnbind(i);
    }
}
