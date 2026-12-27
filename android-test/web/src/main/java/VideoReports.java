package tv.cove.browser;

import org.json.JSONObject;

/** Positions sent by media.js when a video starts, pauses, seeks or ends, including in embedded players. */
final class VideoReports implements Engine.Listener {
    private final BrowserActivity a;
    private Engine.Line source;
    private double length;
    private boolean moving;
    // Once a page video has been seen, short MediaSession clips are adverts.
    boolean seen;
    VideoReports(BrowserActivity owner){a=owner;}
    boolean live(){return source!=null;}
    @Override public void opened(Engine.Line p,String url){}
    @Override public void heard(Engine.Line p,JSONObject m){
        if(a.isDestroyed())return;
        if(m.has("clues")){a.check.heard(m.optJSONArray("clues"),true);return;}
        if(m.optBoolean("end")){release(p);return;}
        double position=m.optDouble("p",-1),duration=m.optDouble("d",0);
        if(!(position>=0)||!(duration>=90)||duration>172800)return;
        boolean play=m.optBoolean("play"),run=m.optBoolean("run");
        if(source!=p){
            // A restored paused video counts until another one plays. A shorter clip never replaces the main video.
            if(!play&&(source!=null||position<=0)||source!=null&&moving&&length>duration)return;
            source=p;
        }
        seen=true;length=duration;moving=play;
        a.videoReport(position,duration,m.optDouble("r",1),play,run);
    }
    @Override public void closed(Engine.Line p){if(!a.isDestroyed())release(p);}
    private void release(Engine.Line p){
        if(source!=p)return;
        source=null;moving=false;a.videoGone();
    }
    boolean command(String op){return command(op,0);}
    boolean command(String op,int by){
        if(source==null)return false;
        try{source.send(new JSONObject().put("op",op).put("by",by));return true;}
        catch(Exception closed){return false;}
    }
}
