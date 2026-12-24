package tv.cove.browser;
import java.io.*;
import java.util.*;
/** Reads pages captured by test-pages.js and makes the same decision as the player. Fields are split by tabs, clues by \u0001. */
class EpisodePageTest{
    public static void main(String[] args)throws Exception{
        String names=EpisodeGuideTest.record(1,"Pilot","Cat's in the Bag...","...And the Bag's in the River","Cancer Man","Gray Matter","Crazy Handful of Nothin'","A No-Rough-Stuff-Type Deal")+
            EpisodeGuideTest.record(2,"Seven Thirty-Seven","Grilled","Bit by a Dead Bee","Down","Breakage","Peekaboo","Negro y Azul","Better Call Saul");
        ShelfList shelf=new ShelfList("tt1\tSeverance\t2\t3\t1:9,2:10\ntt2\tThe Office\t1\t1\t1:6\ntt3\tYou\t1\t1\t1:10\ntt4\tInception\t0\t0\t\ntt5\tBreaking\t1\t1\t1:5\ntt6\tDark\t1\t1\t1:10");
        BufferedReader in=new BufferedReader(new InputStreamReader(System.in,"UTF-8"));
        int ran=0,wrong=0;
        for(String line;(line=in.readLine())!=null;ran++){
            String[] f=line.split("\t",-1);
            String[] live=f[3].split("\u0001",-1);
            List<String> clues=f[4].isEmpty()?new ArrayList<>():Arrays.asList(f[4].split("\u0001"));
            String[] at=f[1].split("x");int s=Integer.parseInt(at[0]),n=Integer.parseInt(at[1]);
            EpisodeGuide g=new EpisodeGuide(names,"Breaking Bad","");
            int other=shelf.named("Breaking Bad",live),r=g.judge(live,clues,s,n);
            String got=other>=0?shelf.name(other):r==EpisodeGuide.NONE?"none":r==EpisodeGuide.TITLE?"title":r==EpisodeGuide.SAME?"same":"S"+g.season+"E"+g.episode;
            if(!got.equals(f[2])){wrong++;System.out.println("FAIL "+f[0]+": "+got+", expected "+f[2]+"\n  "+f[3].replace('\u0001','|')+"\n  "+clues);}
        }
        System.out.println((wrong==0?"PASS ":wrong+" wrong of ")+ran+" web page situations");
        if(wrong>0||ran==0)System.exit(1);
    }
}
