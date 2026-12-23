package tv.cove.browser;
class MotionTest{
    static float travel(int fps){
        RemoteMotion m=new RemoteMotion();m.press(22,0);
        float x=0;
        for(int i=1;i<=fps;i++)x+=m.distance(Math.round(i*1000f/fps));
        return x;
    }
    public static void main(String[] args){
        RemoteMotion m=new RemoteMotion();m.press(20,0);
        assert m.distance(80)==0;assert m.distance(115)>0;
        m.press(19,120);m.release(20);assert m.direction()==19;
        assert m.distance(1000)<115;m.release(19);assert m.distance(1100)==0;
        assert Math.abs(travel(60)-travel(90))<10;
        assert Math.abs(travel(60)-travel(15))<45:"a busy TV keeps the same cursor speed";
        assert travel(60)>640;
        System.out.println("Motion passed, 1s distance at 60/90Hz in dp: "+travel(60)+" / "+travel(90));
    }
}
