package tv.cove.browser;

import android.app.AlertDialog;
import android.app.TimePickerDialog;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.drawable.ColorDrawable;
import android.view.View;
import java.util.Calendar;
import java.util.Locale;
import tv.cove.input.Popup;

/** App-local, non-interactive tint. No periodic work while disabled or paused. */
final class NightLight {
    final BrowserActivity a;
    final View surface;
    final SharedPreferences prefs;
    final ColorDrawable tint=new ColorDrawable(Color.TRANSPARENT);
    final Runnable tick=this::refresh;
    boolean active,shown;
    NightLight(BrowserActivity owner,View view){
        a=owner;surface=view;prefs=a.getPreferences(0);
        surface.addOnLayoutChangeListener((v,l,t,r,b,ol,ot,or,ob)->{if(shown)tint.setBounds(0,0,r-l,b-t);});
    }
    int mode(){return Math.max(0,Math.min(2,prefs.getInt("nightMode",0)));}
    int strength(){return Math.max(0,Math.min(100,prefs.getInt("nightStrength",35)));}
    int start(){return Math.max(0,Math.min(1439,prefs.getInt("nightStart",1320)));}
    int end(){return Math.max(0,Math.min(1439,prefs.getInt("nightEnd",420)));}
    static boolean inside(int at,int start,int end){return start!=end&&(start<end?at>=start&&at<end:at>=start||at<end);}
    void refresh(){
        surface.removeCallbacks(tick);
        Calendar d=Calendar.getInstance();
        int minute=d.get(Calendar.HOUR_OF_DAY)*60+d.get(Calendar.MINUTE);
        boolean show=active&&strength()>0&&(mode()==1||mode()==2&&inside(minute,start(),end()));
        if(show){
            tint.setColor(Color.argb(Math.round(strength()*1.53f),255,155,40));
            tint.setBounds(0,0,surface.getWidth(),surface.getHeight());
            if(!shown)surface.getOverlay().add(tint);
        }else if(shown)surface.getOverlay().remove(tint);
        shown=show;
        if(active&&mode()==2)surface.postDelayed(tick,60000-d.get(Calendar.SECOND)*1000-d.get(Calendar.MILLISECOND)+50);
    }
    void resume(){active=true;refresh();}
    void pause(){active=false;refresh();}
    void close(){pause();}
    String time(int v){return String.format(Locale.ROOT,"%02d:%02d",v/60,v%60);}
    void change(String k,int value){prefs.edit().putInt(k,value).apply();refresh();open();}
    void pick(String key,int minute){
        TimePickerDialog d=new TimePickerDialog(a,(v,h,m)->change(key,h*60+m),minute/60,minute%60,true);
        Popup.inputs(d);d.show();
    }
    void open(){
        String[] modes={"Off","On","Scheduled"};
        a.menu.dialog=Popup.grid(a,"Night light",new String[]{
            "Mode · "+modes[mode()],"Intensity · "+strength()+"%","Decrease intensity","Increase intensity",
            "Starts · "+time(start()),"Ends · "+time(end())},-1,"Done",(d,i)->{
            if(i==0)change("nightMode",(mode()+1)%3);
            else if(i==1)change("nightStrength",(strength()+10)%110);
            else if(i==2)change("nightStrength",Math.max(0,strength()-5));
            else if(i==3)change("nightStrength",Math.min(100,strength()+5));
            else if(i==4)pick("nightStart",start());
            else if(i==5)pick("nightEnd",end());
        },null);
    }
}
