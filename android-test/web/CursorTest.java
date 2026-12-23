package tv.cove.browser;
class CursorTest{
    static final int UP=19,DOWN=20,RIGHT=22;
    static CursorPath at(float x,float y){CursorPath p=new CursorPath(2);p.bounds(1880,1040);p.place(x,y);return p;}
    static long run(CursorPath p,long from,int frames,boolean waiting){
        for(int i=0;i<frames;i++)p.frame(from+=16,waiting);
        return from;
    }
    public static void main(String[] args){
        // A tap is one 8 dp step.
        CursorPath p=at(100,100);p.press(RIGHT,0,false,false);run(p,0,4,false);p.stop(64,66);
        assert p.x==116&&p.y==100&&!p.busy();
        // A tap whose release was stuck for 280 ms still ends as a tap, and the picture eases back.
        p=at(100,100);p.press(RIGHT,0,false,false);long now=run(p,0,21,false);
        float ran=p.x;assert ran>200;p.stop(50,now);
        assert p.x==116&&p.shownX()==ran&&p.busy():"no jump";
        float before=ran;
        for(int i=0;i<20&&p.busy();i++){p.frame(now+=16,false);assert p.shownX()<=before&&p.shownX()>=116;before=p.shownX();}
        assert p.shownX()==116&&!p.busy();
        // A prompt release stops where it is.
        p=at(100,100);p.press(RIGHT,0,false,false);now=run(p,0,40,false);ran=p.x;p.stop(now-10,now);
        assert p.x==ran&&!p.busy();
        // A late release after a long hold returns to that moment, even once old positions are overwritten.
        p=at(0,100);p.bounds(9000,1040);p.press(RIGHT,0,false,false);now=run(p,0,100,false);ran=p.x;
        now=run(p,now,10,false);p.stop(now-160,now);assert p.x==ran;
        // Nothing moves while the main thread is stuck, then it carries on.
        p=at(100,100);p.press(RIGHT,0,false,false);now=run(p,0,30,false);ran=p.x;
        now=run(p,now,30,true);assert p.x==ran;run(p,now,1,false);assert p.x>ran&&p.x<ran+60;
        // The bottom edge scrolls the page, except in fullscreen, and never by more than one slow frame at once.
        p=at(100,1040);p.press(DOWN,0,false,false);assert p.y==1040&&p.scrollY==8;
        run(p,0,60,false);assert p.scrollY==CursorPath.SCROLL;
        p.stop(900,1000);assert p.scrollY==0:"no scrolling after release";
        p=at(100,1040);p.press(DOWN,0,false,true);run(p,0,60,false);assert p.scrollY==0;
        // Scroll mode leaves the cursor alone.
        p=at(100,100);p.press(UP,0,true,false);assert p.y==100&&p.scrollY==-12;
        // A stick moves, takes over from the arrows and stops.
        p=at(100,100);p.press(RIGHT,0,false,false);p.tilt(0,1,0,0,false);assert p.direction()==0&&p.moving();
        now=run(p,0,30,false);assert p.y>400&&p.x==116;p.stop(now,now);ran=p.y;run(p,now,5,false);assert p.y==ran;
        System.out.println("Cursor path passed");
    }
}
