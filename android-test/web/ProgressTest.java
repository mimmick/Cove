package tv.cove.browser;
class ProgressTest {
 public static void main(String[] args){
  // Site resumes at 19:30 of 20:00 right after opening. No event arrives until the next episode begins.
  PlaybackClock c=new PlaybackClock();EpisodeChange e=new EpisodeChange();e.start(1,4);
  c.set(0,1200,1,true,1000);e.position(0,1200,0);
  c.set(1170,1200,1,true,1200);e.position(1170,1200,200);
  assert c.position(11200)==1180000;
  assert c.position(99999)==1200000:"stops at the end";
  e.reached(c.position(31200)/1000d,c.duration,30200);
  c.set(0,1300,1,true,31300);e.position(0,1300,30300);
  assert "".equals(e.take(31000));
  // Credits longer than two minutes with no player events in between.
  EpisodeChange l=new EpisodeChange();l.start(1,1);
  l.position(2300,2700,0);l.reached(2700,2700,400000);l.position(0,2700,401000);
  assert "".equals(l.take(401500));
  // Seeking either way moves the clock. Pausing and buffering hold it.
  c.set(600,1300,1,true,0);assert c.position(5000)==605000;
  c.set(100,1300,2,true,5000);assert c.position(10000)==110000;
  c.run(false,10000);assert c.position(90000)==110000;
  c.set(Double.NaN,1300,1,true,90000);assert c.position(90000)==110000;
  EpisodeChange s=new EpisodeChange();s.start(1,1);
  s.reached(500,1200,0);s.position(10,1200,1000);assert s.take(1000)==null:"rewinding mid-episode is not a new episode";
  // The page restores a paused video near the end, then the viewer moves on without pressing Play.
  EpisodeChange q=new EpisodeChange();q.start(2,3);q.position(1180,1200,0);q.changed=true;
  q.position(0,1250,0);assert "".equals(q.take(700));
  // The site hides its video until Play, but the last visit ended near the end.
  EpisodeChange r=new EpisodeChange();r.start(2,3);r.resumedLate();r.position(0,1250,0);assert "".equals(r.take(700));
  // Resuming the same episode late does not ask.
  EpisodeChange t=new EpisodeChange();t.start(2,3);t.resumedLate();t.position(1180,1200,0);assert t.take(700)==null;
  c.clear();assert !c.known();
  System.out.println("PASS late resume, silent credits, seeks, speed, pause and buffering");
 }
}
