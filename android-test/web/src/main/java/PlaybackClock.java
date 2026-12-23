package tv.cove.browser;

// Extends the last reported position between player events, so nothing polls the page.
final class PlaybackClock {
    private long base=-1,at;
    private double rate=1;
    double duration;
    boolean running;
    boolean known(){return base>=0;}
    void set(double seconds,double length,double speed,boolean run,long now){
        if(!(seconds>=0)||Double.isInfinite(seconds))return;
        base=Math.round(seconds*1000);at=now;running=run;
        rate=speed>0&&speed<=16?speed:1;
        duration=length>0&&!Double.isInfinite(length)?length:0;
    }
    void run(boolean on,long now){
        if(known())base=position(now);
        at=now;running=on;
    }
    long position(long now){
        if(!known())return -1;
        long value=base+(running?Math.round(Math.max(0,now-at)*rate):0);
        return duration>0?Math.min(value,Math.max(base,Math.round(duration*1000))):value;
    }
    void clear(){base=-1;running=false;duration=0;rate=1;}
}
