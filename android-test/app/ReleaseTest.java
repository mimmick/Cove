package tv.cove.home;

import org.json.*;

/** Which release each channel and browser version is offered. */
public final class ReleaseTest {
    private static JSONObject release(String tag,boolean beta,String... files)throws Exception{
        JSONArray assets=new JSONArray();
        for(String f:files)assets.put(new JSONObject().put("name",f).put("state","uploaded").put("size",1000)
            .put("digest","sha256:"+"a".repeat(64)).put("browser_download_url","https://github.com/o/r/releases/download/"+tag+"/"+f));
        return new JSONObject().put("tag_name",tag).put("draft",false).put("prerelease",beta).put("published_at","2026-01-01").put("assets",assets);
    }
    private static JSONObject player(String v,boolean beta,boolean both)throws Exception{
        String github="CovePlayer-"+v+"-armeabi-v7a.apk",play="CovePlayer-Play-"+v+"-armeabi-v7a.apk";
        return both?release("player-v"+v,beta,play,github):release("player-v"+v,beta,github);
    }
    private static Release.Track check(boolean browser,String installed,boolean beta,boolean play,boolean swap,JSONObject... list)throws Exception{
        Release.Track home=new Release.Track(Release.App.HOME,"home-v",browser?"0.9.48":installed,null),
            web=new Release.Track(Release.App.PLAYER,"player-v",browser?installed:null,"armeabi-v7a");
        Release.Track t=browser?web:home;
        t.beta=beta;t.play=play;t.swap=swap;
        Release.Catalog c=new Release.Catalog("o/r",home,web,java.util.Collections.emptyList());
        c.add(new JSONArray(java.util.Arrays.asList(list)));
        return t;
    }
    private static void is(Object got,Object want){if(!java.util.Objects.equals(got,want))throw new AssertionError(got+" instead of "+want);}
    private static String tag(Release.Track t){return t.next==null?null:t.next.tag+(t.next.beta?"b":"")+(t.next.play?"p":"");}
    public static void main(String[] none)throws Exception{
        JSONObject[] home={release("home-v0.9.50",true,"Cove-0.9.50.apk"),release("home-v0.9.49",false,"Cove-0.9.49.apk")};
        is(tag(check(false,"0.9.48",false,false,false,home)),"0.9.49");
        is(tag(check(false,"0.9.48",true,false,false,home)),"0.9.50b");
        // Back on stable with a beta installed: no older version is offered.
        is(tag(check(false,"0.9.50",false,false,false,home)),null);
        // A stable release newer than the last beta reaches both channels.
        is(tag(check(false,"0.9.50",true,false,false,release("home-v0.9.51",false,"Cove-0.9.51.apk"),home[0])),"0.9.51");
        // One channel does not change the other app.
        is(tag(check(true,"1.13.1",false,false,false,home[0],player("1.13.2",true,true))),null);
        JSONObject[] web={player("1.14.0",true,true),player("1.13.1",false,true),player("1.12.4",false,false)};
        is(tag(check(true,"1.12.4",false,false,false,web)),"1.13.1");
        is(tag(check(true,"1.12.4",true,false,false,web)),"1.14.0b");
        // The other browser of the same version, but never of an older one.
        is(tag(check(true,"1.13.1",false,true,true,web)),"1.13.1p");
        is(tag(check(true,"1.13.1",false,false,true,web)),"1.13.1");
        is(tag(check(true,"1.13.1",true,true,true,web)),"1.14.0bp");
        is(tag(check(true,"1.14.0",false,true,true,web)),null);
        is(tag(check(true,"1.13.1",false,true,false,web)),null);
        is(check(true,"1.13.1",false,true,true,web).summary(),"Cove Player Browser   GitHub 1.13.1 → Google Play 1.13.1");
        is(check(true,"1.14.0",false,true,true,web).summary(),"Cove Player Browser   No Google Play version to switch to yet");
        // A first install, and a release that has no file for the chosen version.
        is(tag(check(true,null,false,true,false,web)),"1.13.1p");
        is(tag(check(true,null,false,true,false,web[2])),null);
        System.out.println("PASS stable and beta, GitHub and Google Play browser, switching and no downgrades");
    }
}
