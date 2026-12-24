package tv.cove.browser;

import android.os.SystemClock;
import android.content.Intent;

final class Viewing {
    String page="",media="",album="",file="";
    private long since,total,session;
    long watched(){return session+(since==0?0:SystemClock.elapsedRealtime()-since);}
    private double position,duration;
    private Intent pending;
    private String sent="";
    static String clean(String value){
        if(value==null)return "";
        String s=value.trim();
        if(s.contains("://")||s.contains("?token=")||s.length()>250)return "";
        return s.replaceAll("[\\p{Cntrl}]"," ").trim();
    }
    /** A first guess for a show's name, without the site name or episode number. */
    String suggestion(){
        String s=media.isEmpty()?page:media;
        s=s.replaceFirst("(?i)^\\s*(watch|stream)\\s+","").split("(?i)\\s+[|–—-]\\s+|\\s*[:·]\\s+|\\s+\\(?s(?:eason)?\\s*\\d|\\s+\\d{1,2}x\\d|\\s+ep(?:isode)?\\s*\\d|\\s+online\\b",2)[0].trim();
        return s.length()>100?"":s;
    }
    void location(String url){
        String f=android.net.Uri.parse(url).getLastPathSegment();
        file=f!=null&&f.matches("(?i).+\\.(mp4|mkv|webm|m4v)")?clean(f):"";
    }
    void metadata(String title,String collection){
        String next=clean(title);
        if(!media.isEmpty()&&!next.equals(media)){
            boolean live=since!=0;
            stop();if(live)play();
        }
        media=next;album=clean(collection);
    }
    void play(){if(since==0)since=SystemClock.elapsedRealtime();}
    void progress(double p,double d){position=p;duration=d;}
    void pause(){
        if(since==0)return;
        long delta=SystemClock.elapsedRealtime()-since;total+=delta;session+=delta;since=0;
        // Resuming late in an episode counts the part that was skipped.
        if(Math.max(total,total>=3000?(long)(position*1000):0)<25000||(duration>0&&duration<90))return;
        String key=media+"|"+page+"|"+file+"|"+album;
        if(key.equals(sent)&&position<duration*.95)return;
        pending=new Intent("tv.cove.PLAYBACK").setClassName("tv.cove.launcher","tv.cove.home.VisitReceiver")
            .putExtra("media",media).putExtra("page",page).putExtra("file",file).putExtra("album",album)
            .putExtra("finished",duration>=90&&position>=duration*.95&&position<=duration+3);
    }
    void stop(){pause();total=0;position=duration=0;media=album="";}
    void report(BrowserActivity a){
        pause();
        if(pending==null)return;
        try{
            if(a.getPackageManager().checkSignatures(a.getPackageName(),"tv.cove.launcher")==android.content.pm.PackageManager.SIGNATURE_MATCH)
                a.sendBroadcast(pending);
        }catch(RuntimeException ignored){}
        sent=media+"|"+page+"|"+file+"|"+album;pending=null;
    }
}
