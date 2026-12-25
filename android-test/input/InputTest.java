package tv.cove.input;

class InputTest {
    public static void main(String[] args){
        Presses p=new Presses();
        // Two identical controllers hold the same button. One letting go leaves the other.
        p.add(5,96);p.add(9,96);
        assert p.remove(5,96)&&p.has(9,96)&&!p.has(5,96)&&!p.remove(5,96);
        p.add(-1,22);assert p.device()==-1&&p.key()==22;p.add(9,21);assert p.device()==9&&p.key()==21;
        assert p.remove(9,21)&&p.device()==-1&&p.key()==22;
        assert p.forget(9)&&!p.forget(9)&&!p.isEmpty();
        for(int i=0;i<40;i++)p.add(i,i);
        for(int i=39;i>=0;i--){assert p.device()==i&&p.key()==i;assert p.remove(i,i);}
        assert p.device()==-1;p.clear();assert p.isEmpty();

        Sticks s=new Sticks();
        s.of(1).arrow=22;assert s.of(2).arrow==0&&s.of(1).arrow==22;
        for(int i=3;i<20;i++)s.of(i).hat=i;
        assert s.of(1).arrow==22&&s.of(19).hat==19;
        s.forget(1);assert s.of(1).arrow==0&&s.of(19).hat==19;
        // A PlayStation trigger resting at -1 must not scroll. A stick near the middle may.
        assert s.of(2).scroll(-1)==0&&s.of(2).scroll(-.4f)==0&&s.of(2).scroll(.05f)==.05f&&s.of(2).scroll(-1)==-1;
        assert Sticks.hat(0,-1,0)==19&&Sticks.hat(1,0,0)==22&&Sticks.hat(0,0,19)==0;
        assert Sticks.hat(1,-1,19)==19&&Sticks.hat(1,-1,22)==22&&Sticks.hat(1,0,19)==22&&Sticks.hat(-1,1,0)==21;
        System.out.println("PASS separate presses, sticks, D-pads and triggers for each device");
    }
}
