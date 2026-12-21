package tv.cove.home;
import java.net.*;
final class DisneyTitle {
    static boolean valid(URL u){
        return "https".equals(u.getProtocol())&&u.getUserInfo()==null&&u.getPort()==-1
            &&("www.disneyplus.com".equals(u.getHost())||"disneyplus.com".equals(u.getHost()))
            &&u.getPath().matches(".*/(browse/entity-|series/|movies?/|video/|play/).+");
    }
    static String resolve(String link){
        try{
            URL u=new URL(link);
            if(!valid(u))return "";
            if(u.getPath().contains("/browse/entity-"))return link;
            HttpURLConnection c=(HttpURLConnection)u.openConnection();
            try{
                c.setInstanceFollowRedirects(false);c.setConnectTimeout(1800);c.setReadTimeout(8000);
                c.setRequestMethod("HEAD");
                if(c.getResponseCode()<300)return link;
                String location=c.getHeaderField("Location");
                if(location!=null){
                    URL next=new URL(u,location);
                    if(valid(next)&&next.getPath().contains("/browse/entity-"))return next.toString();
                }
            }finally{c.disconnect();}
            return link;
        }catch(MalformedURLException invalid){return "";}
        catch(Exception offline){return link;}
    }
}
