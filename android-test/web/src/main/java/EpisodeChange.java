package tv.cove.browser;

// Only run on title changes or a jump back near the start, never poll the page.
final class EpisodeChange {
    String stable="",current="",candidate="",previousTitle="";
    long baseline,asked=-1,nearEnd=-1,restarted=-1;
    boolean changed;
    boolean linked;
    /** Why take() answered: a title named the episode, or the video began again on this page, on a new page or after the last visit. */
    static final int NAMED=0,AGAIN=1,MOVED=2,LEFT=3;
    int cause;
    private boolean moved,left;
    /** The page address changed. */
    void moved(){moved=true;}
    void start(int season,int episode){if(season>0&&episode>0){linked=true;stable=current="S"+season+" E"+episode;}}
    void title(String code,String title,long watched){
        if(!title.isEmpty()){
            if(!previousTitle.isEmpty()&&!previousTitle.equals(title))changed=true;
            previousTitle=title;
        }
        if(!code.startsWith("S")||code.equals(current))return;
        if(!current.isEmpty()&&(linked||watched-baseline>=25000&&next(current,code)))candidate=code;
        if(linked&&code.equals(stable))candidate="";current=code;baseline=watched;
    }
    static boolean next(String from,String to){
        String[] a=from.substring(1).split(" E"),b=to.substring(1).split(" E");
        int s=Integer.parseInt(a[0]),n=Integer.parseInt(a[1]),t=Integer.parseInt(b[0]),m=Integer.parseInt(b[1]);
        return s==t&&m==n+1||t==s+1&&m==1;
    }
    // The last visit to this episode stopped near its end. Some sites show no video until Play.
    void resumedLate(){if(linked){nearEnd=0;restarted=-1;left=true;}}
    boolean late(){return nearEnd>=0;}
    // Players are quiet while credits run, so note how far playback got before the next change.
    void reached(double pos,double duration,long watched){
        if(duration>=300&&pos>=duration*.85){nearEnd=watched;restarted=-1;moved=left=false;}
    }
    void position(double pos,double duration,long watched){
        if(duration<300||pos<0)return;
        if(pos>=duration*.85){nearEnd=watched;restarted=-1;changed=moved=left=false;}
        if(restarted<0&&pos<100&&nearEnd>=0&&watched-nearEnd<120000&&(linked||watched>=120000))restarted=watched;
    }
    String take(long watched){
        if((!linked||candidate.isEmpty())&&asked>=0&&watched-asked<25000){candidate="";return null;}
        if(candidate.isEmpty()&&!((changed||linked)&&restarted>=0&&watched-restarted<12000))return null;
        String result=candidate;
        cause=!result.isEmpty()?NAMED:left?LEFT:moved?MOVED:AGAIN;moved=left=false;
        stable=current;asked=watched;candidate="";changed=false;nearEnd=restarted=-1;
        return result;
    }
}
