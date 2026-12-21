package tv.cove.browser;
public class TopBarTest {
 public static void main(String[] args) {
   TopBar b=new TopBar();
   assert !b.visible()&&!b.arrow(false,true,8);
   assert b.arrow(false,true,0);
   assert !b.arrow(true,true,0)&&!b.arrow(false,false,0);
   assert b.backAction(true)==TopBar.Action.EXIT_VIDEO;
   assert b.backAction(false)==TopBar.Action.OPEN;
   assert b.hover(false,350,8,8,false,0,54,26);
   assert !b.hover(true,350,0,8,false,0,54,26);
   assert !b.hover(false,350,12,8,false,0,54,26);
   assert b.hover(false,350,22,8,true,323,54,26);
   assert !b.hover(false,300,22,8,true,323,54,26);
   assert !b.hover(false,350,28,8,true,323,54,26);
   b.show(false);
   assert b.backAction(false)==TopBar.Action.CLOSE;
   assert !b.hover(false,350,1,8,true,323,54,26);
   assert b.visible()&&!b.arrow(false,true,0);
   b.hide();assert !b.visible();
   b.show(true);assert !b.visible();
   for(int w:new int[]{960,1280,1920,3840}){
     assert TopBar.left(0,w,56)==0;
     assert TopBar.left(w/2,w,56)==w/2-28;
     assert TopBar.left(w,w,56)==w-56;
   }
   System.out.println("Top edge, fullscreen exclusion, show/hide and handle bounds passed");
 }
}
