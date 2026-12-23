package tv.cove.browser;
class MotionTest{
    static float travel(int fps){
        RemoteMotion m=new RemoteMotion();m.press(22,0);
        float x=0;
        for(int i=1;i<=fps;i++)x+=m.distance(Math.round(i*1000f/fps));
        return x;
    }
    static void hitches(){
        // A tap whose release waits behind a 300 ms stall must not send the cursor across the page.
        RemoteMotion m=new RemoteMotion();m.press(22,0);
        assert m.distance(16)==0;assert m.distance(316)==0:"a stall is not a long press";
        // Loading pages mix short and long frames. No single step may leap.
        int[] gaps={16,17,50,16,120,16,33,16,300,17,16,66,16};
        m.press(22,0);long now=0;
        for(int i=0;i<60;i++)m.distance(now+=16);
        float usual=m.distance(now+=16),before=usual;
        for(int i=0;i<130;i++){
            float step=m.distance(now+=gaps[i%gaps.length]);
            assert step<usual*2.2f:"no leap";
            assert Math.abs(step-before)<usual*.55f:"no sudden speed change";
            before=step;
        }
    }
    public static void main(String[] args){
        RemoteMotion m=new RemoteMotion();m.press(20,0);
        for(int t=16;t<=80;t+=16)assert m.distance(t)==0;
        assert m.distance(96)>0;
        m.press(19,120);m.release(20);assert m.direction()==19;
        assert m.distance(1000)<115;m.release(19);assert m.distance(1100)==0;
        assert Math.abs(travel(60)-travel(90))<10;
        assert Math.abs(travel(60)-travel(30))<45:"a busy TV keeps the same cursor speed";
        assert travel(60)>640;
        hitches();
        System.out.println("Motion passed, 1s distance at 60/90Hz in dp: "+travel(60)+" / "+travel(90));
    }
}
