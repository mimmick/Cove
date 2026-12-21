package tv.cove.browser;
import java.net.*;
import java.util.regex.Pattern;

final class Address {
    static final String LITE="https://lite.duckduckgo.com/lite/?q=";
    static final String STANDARD="https://duckduckgo.com/?q=";
    private static final Pattern SCHEME=Pattern.compile("^[a-zA-Z][a-zA-Z0-9+.\\-]*:");
    private static final Pattern PORT=Pattern.compile("^(?:localhost|[\\w.-]+\\.[\\w-]+):[0-9]+(?:[/?#].*)?$",Pattern.CASE_INSENSITIVE);
    private static final Pattern SPACE=Pattern.compile("\\s");
    static boolean web(String url) {
        try {
            URI u=new URI(url);
            return ("https".equalsIgnoreCase(u.getScheme())||"http".equalsIgnoreCase(u.getScheme()))
                && u.getHost()!=null && u.getRawUserInfo()==null && u.getPort()<=65535;
        }catch(Exception e){return false;}
    }
    static String resolve(String value){return resolve(value,true);}
    static String resolve(String value, boolean lite) {
        String text=value.trim();
        if(text.isEmpty()||text.indexOf('\\')>=0||text.indexOf('\n')>=0||text.indexOf('\r')>=0)return null;
        if(text.regionMatches(true,0,"http:",0,5)||text.regionMatches(true,0,"https:",0,6))return web(text)?text:null;
        if(text.indexOf(':')>=0 && SCHEME.matcher(text).find() && !PORT.matcher(text).matches())return null;
        if((text.contains(".")||text.regionMatches(true,0,"localhost",0,9)||text.startsWith("["))&&!SPACE.matcher(text).find()){
            String url="https://"+text;
            if(web(url))return url;
            if(text.contains("@"))return null;
        }
        try{return (lite?LITE:STANDARD)+URLEncoder.encode(text,"UTF-8");}
        catch(Exception e){return null;}
    }
    static String editable(String url){
        for(String prefix:new String[]{LITE,STANDARD}){
            if(url.startsWith(prefix)){
                int end=url.indexOf('&',prefix.length());
                String term=url.substring(prefix.length(),end<0?url.length():end);
                try{return URLDecoder.decode(term,"UTF-8");}catch(Exception ignored){}
            }
        }
        return web(url)?url:"";
    }
}
