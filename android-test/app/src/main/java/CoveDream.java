package tv.cove.home;
import android.service.dreams.DreamService;
public class CoveDream extends DreamService {
    private Gallery gallery;
    @Override public void onAttachedToWindow(){
        super.onAttachedToWindow();
        setInteractive(false);setFullscreen(true);setScreenBright(false);
        gallery=new Gallery(this);setContentView(gallery);
    }
    @Override public void onDetachedFromWindow(){
        if(gallery!=null){gallery.close();gallery=null;}
        super.onDetachedFromWindow();
    }
}
