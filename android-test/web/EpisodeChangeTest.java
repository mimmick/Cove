package tv.cove.browser;
class EpisodeChangeTest {
 public static void main(String[] args){
  EpisodeChange c=new EpisodeChange();
  c.title("S1 E2","A",0);c.title("S1 E2","A",30000);
  assert c.take(30000)==null;
  c.title("S1 E3","B",60000);assert "S1 E3".equals(c.take(60000));assert c.take(61000)==null;
  c.title("S2 E1","C",140000);assert "S2 E1".equals(c.take(140000));
  c.position(1100,1200,300000);c.position(0,1200,301000);assert c.take(301000)==null;
  c.title("","Another title",302000);assert "".equals(c.take(302000));
  assert c.take(400000)==null;
  System.out.println("PASS sequential title, replay suppression, season change, seek, end/restart");
 }
}
