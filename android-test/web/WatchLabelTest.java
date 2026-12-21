package tv.cove.browser;
class WatchLabelTest {
 public static void main(String[] args){
  if(!WatchLabel.episode("Saved S1 E1","Lost.S02E04.mp4").equals("S2 E4")||
   !WatchLabel.episode("","Season 2 Episode 7").equals("S2 E7")||
   !WatchLabel.episode("Saved S1 E1","Video").equals("Saved S1 E1")||
   !WatchLabel.episode("","S1E2","2x3").equals("Episode uncertain")||
   !WatchLabel.clock(754000).equals("12:34"))throw new AssertionError();
  System.out.println("PASS timer format, title parsing, saved fallback and conflicts");
 }
}
