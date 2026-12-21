package tv.cove.browser;

import java.util.regex.*;

final class WatchLabel {
    private static final Pattern CODE=Pattern.compile("(?i)\\b(?:s(?:eason)?\\s*(\\d{1,3})[\\s,:|·–—-]*e(?:p(?:isode)?)?\\s*#?(\\d{1,4})|(\\d{1,2})x(\\d{1,3}))\\b");
    static String episode(String fallback,String... titles){
        String hit="";
        for(String title:titles){
            if(title==null)continue;
            Matcher m=CODE.matcher(title.replace('_',' ').replace('.',' '));
            if(!m.find())continue;
            int off=m.group(1)==null?2:0;
            int s=Integer.parseInt(m.group(1+off)),e=Integer.parseInt(m.group(2+off));
            if(s==0||e==0)continue;
            String next="S"+s+" E"+e;
            if(!hit.isEmpty()&&!hit.equals(next))return "Episode uncertain";
            hit=next;
        }
        return hit.isEmpty()?fallback:hit;
    }
    static String clock(long ms){
        long secs=ms/1000;
        return (secs/60)+":"+(secs%60<10?"0":"")+(secs%60);
    }
}
