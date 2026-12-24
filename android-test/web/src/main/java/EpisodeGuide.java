package tv.cove.browser;

import java.text.Normalizer;
import java.util.*;
import java.util.regex.*;

// Compares what a page says with the episodes of the My List show that opened it.
// The titles stay in the one string the launcher sent, and are read in place, so nothing is indexed or kept.
final class EpisodeGuide {
    static final int NONE=0,TITLE=1,SAME=2,OTHER=3;
    /** What gave an OTHER answer away: the episode's name, its number, both, or a number without a season. */
    static final int NAME=1,CODE=2,BOTH=3,NUMBER=4;
    private static final char FIELD='\u001f',SEASON='\u001e';
    private static final Pattern PART=Pattern.compile("\\s+[-–—~]\\s+|[|·•»:/\\\\()\\[\\]]");
    private static final Pattern ONLY=Pattern.compile("(?i)\\b(?:episode|ep)\\s*[.#]?\\s*(\\d{1,4})\\b");
    private static final Pattern NOISE=Pattern.compile(
        " (?:watch|stream|streaming|online|free|hd|full|episodes?|ep|season|s\\d{1,3}|e\\d{1,4}|s\\d{1,3}e\\d{1,4}|\\d{1,2}x\\d{1,3}|\\d{3,4}p|\\d+)(?= )");
    private static final Pattern CODED=Pattern.compile("^ (?:s\\d{1,3} ?e\\d{1,4}|\\d{1,2}x\\d{1,3}|season \\d|episode \\d|ep \\d)");
    private static final Pattern PLAIN=Pattern.compile(
        " (?:(?:episode|ep|part|chapter|season|volume|special|s|e)(?: \\d+)*|tba|tbd|untitled|finale|trailer|\\d+) ");
    private final String names,show,original;
    private final StringBuilder name=new StringBuilder(64);
    int season,episode;
    String title="";
    /** For OTHER: one of the clues above and which text it came from (see EpisodeReason.place). */
    int clue;
    /** A different number that stood beside a matching name, or empty. */
    String clash="";
    char spot;
    /** names holds one record per season: its number, then every episode title in order, empty when unknown. */
    EpisodeGuide(String names,String show,String original){
        this.names=names==null?"":names;this.show=flat(show);this.original=flat(original);
    }
    /** Lower case words with single spaces around them, so a search only finds whole words. */
    static String flat(String text){
        StringBuilder b=new StringBuilder();append(b,text==null?"":text,0,text==null?0:text.length());return b.toString();
    }
    private static void append(StringBuilder b,String text,int from,int to){
        b.setLength(0);b.append(' ');
        for(int i=from;i<to;i++){
            char c=text.charAt(i);
            if(c>127&&c!='’'){
                String plain=Normalizer.normalize(text.substring(i,Character.isHighSurrogate(c)&&i+1<to?++i+1:i+1),Normalizer.Form.NFKD);
                for(int n=0;n<plain.length();n++){
                    char p=plain.charAt(n);
                    if(Character.isLetterOrDigit(p)||Character.isSurrogate(p))b.append(Character.toLowerCase(p));
                    else if(Character.getType(p)!=Character.NON_SPACING_MARK&&b.charAt(b.length()-1)!=' ')b.append(' ');
                }
            }else if(Character.isLetterOrDigit(c))b.append(Character.toLowerCase(c));
            else if(c=='&'){if(b.charAt(b.length()-1)!=' ')b.append(' ');b.append("and ");}
            // Cat's and Cats are the same word.
            else if(c!='\''&&c!='’'&&b.charAt(b.length()-1)!=' ')b.append(' ');
        }
        if(b.charAt(b.length()-1)!=' ')b.append(' ');
    }
    private int record(int wanted){
        for(int at=0;at<names.length();at=names.indexOf(SEASON,at)+1){
            int end=names.indexOf(FIELD,at);if(end<0)return -1;
            if(number(at,end)==wanted)return end;
            if(names.indexOf(SEASON,at)<0)return -1;
        }
        return -1;
    }
    private int number(int from,int to){
        int n=0;for(int i=from;i<to;i++){int d=names.charAt(i)-'0';if(d<0||d>9)return -1;n=n*10+d;}return n;
    }
    int count(int wanted){
        int at=record(wanted),n=0;if(at<0)return 0;
        for(;at<names.length()&&names.charAt(at)!=SEASON;at++)if(names.charAt(at)==FIELD)n++;
        return n;
    }
    /** Nearest seasons first, the later one of each pair before the earlier one. */
    private int[] seasons(int from){
        int[] found=new int[64];int size=0;
        for(int at=0;at>=0&&at<names.length()&&size<found.length;){
            int end=names.indexOf(FIELD,at);if(end<0)break;
            int s=number(at,end);if(s>0)found[size++]=s;
            at=names.indexOf(SEASON,at);if(at>=0)at++;
        }
        for(int i=1;i<size;i++){
            int s=found[i],j=i;
            while(j>0&&rank(found[j-1],from)>rank(s,from)){found[j]=found[j-1];j--;}
            found[j]=s;
        }
        return Arrays.copyOf(found,size);
    }
    private static int rank(int s,int from){return s>=from?(s-from)*2-(s>from?1:0):(from-s)*2;}
    /** Season records can be long, so walk one once and remember where each title starts. */
    private int[] starts(int wanted){
        int[] at=new int[count(wanted)+1];int i=record(wanted),n=0;if(i<0)return at;
        for(;i<names.length()&&names.charAt(i)!=SEASON;i++)if(names.charAt(i)==FIELD)at[n++]=i+1;
        at[n]=i+1;return at;
    }
    String name(int s,int n){
        if(n<1||n>count(s))return "";
        int[] at=starts(s);return names.substring(at[n-1],at[n]-1);
    }
    private static boolean generic(CharSequence value){return value.length()<5||PLAIN.matcher(value).matches();}
    /** A long title may sit anywhere in the text. A short one must stand on its own. */
    private boolean seen(String words,String[] parts){
        int length=name.length()-2;
        boolean spaced=name.indexOf(" ",1)<name.length()-1;
        if(length>=9||spaced&&length>=7)return find(words,name)>=0;
        for(String part:parts)if(part.contentEquals(name))return true;
        return false;
    }
    private static int find(String text,StringBuilder key){
        int last=text.length()-key.length();
        for(int i=0;i<=last;i++){
            int n=0;while(n<key.length()&&text.charAt(i+n)==key.charAt(n))n++;
            if(n==key.length())return i;
        }
        return -1;
    }
    private boolean mentions(String words){
        return show.length()>=4&&words.contains(show)||original.length()>=4&&words.contains(original);
    }
    /** The best answer the texts give about season s, episode n. OTHER sets season, episode and title. */
    int check(String[] texts,int s,int n){return check(texts,"mfpl",s,n);}
    private int check(String[] texts,String spots,int s,int n){
        int result=NONE;season=episode=clue=0;title=clash="";spot=0;
        for(int i=0;i<texts.length;i++){
            String text=texts[i];
            if(text==null||text.isEmpty())continue;
            int found=one(text,s,n);
            if(found==SAME)return SAME;
            if(result!=OTHER&&found>result){
                result=found;
                if(found==OTHER){
                    season=season0;episode=episode0;title=name(season,episode);
                    clue=clue0;clash=clash0;spot=i<spots.length()?spots.charAt(i):'p';
                }
            }
        }
        return result;
    }
    /** Titles first, then the labels read from the page, from the most to the least exact. */
    int judge(String[] titles,Iterable<String> clues,int s,int n){
        int best=check(titles,s,n);
        for(char rank='a';rank<='c'&&best<SAME;rank++){
            List<String> texts=new ArrayList<>();StringBuilder spots=new StringBuilder();
            // The page marks the episode chosen in its list with A. It counts the same as a.
            for(String each:clues)if(Character.toLowerCase(each.charAt(0))==rank){texts.add(each.substring(1));spots.append(each.charAt(0));}
            best=Math.max(best,check(texts.toArray(new String[0]),spots.toString(),s,n));
        }
        return best;
    }
    private int season0,episode0,clue0;
    private String clash0="";
    private int one(String raw,int s,int n){
        String text=raw.replace('_',' ').replace('.',' '),words=flat(text);
        boolean titled=mentions(words);
        String[] parts=PART.split(text);
        for(int i=0;i<parts.length;i++)parts[i]=bare(flat(parts[i]));
        words=remove(remove(words,show),original);
        int code=code(text,s);
        boolean named=search(words,parts,s,n);
        int cs=code/10000,cn=code%10000;
        if(named&&season0==s&&episode0==n||cs==s&&cn==n)return SAME;
        if(named){
            boolean full=numbered(text),agrees=code>0&&cn==episode0&&(cs==season0||!full);
            clue0=agrees?BOTH:NAME;clash0=code==0||agrees?"":full?"S"+cs+" E"+cn:"episode "+cn;
            return OTHER;
        }
        if(code>0&&cn<=count(cs)){
            season0=cs;episode0=cn;clue0=numbered(text)?CODE:NUMBER;clash0="";return OTHER;
        }
        return titled?TITLE:NONE;
    }
    private String bare(String part){
        part=remove(remove(part,show),original);
        return NOISE.matcher(part.replace(" |","")).replaceAll("");
    }
    /** True when text names this title: anywhere if it is distinctive, otherwise as a part of its own. */
    static boolean titled(String flat,String text){
        String raw=text.replace('_',' ').replace('.',' ');
        int length=flat.length()-2;
        if(length>=9&&flat.indexOf(' ',1)<flat.length()-1)return EpisodeGuide.flat(raw).contains(flat);
        if(length<2)return false;
        for(String part:PART.split(raw)){
            String words=EpisodeGuide.flat(part);
            if(words.equals(flat)||NOISE.matcher(words).replaceAll("").equals(flat)||words.startsWith(flat)&&CODED.matcher(words.substring(flat.length()-1)).find())return true;
        }
        return false;
    }
    private static String remove(String text,String key){return key.length()<4?text:text.replace(key," | ");}
    private static boolean numbered(String text){return WatchLabel.episode("",text).startsWith("S");}
    /** Season and episode as one number, taking the current season when only the episode is given. */
    private static int code(String text,int current){
        String hit=WatchLabel.episode("",text);
        if(hit.startsWith("S")){
            int e=hit.indexOf(" E");
            return Integer.parseInt(hit.substring(1,e))*10000+Integer.parseInt(hit.substring(e+2));
        }
        Matcher m=ONLY.matcher(text);
        return hit.isEmpty()&&m.find()&&Integer.parseInt(m.group(1))>0?current*10000+Integer.parseInt(m.group(1)):0;
    }
    /** The current episode, then one after, one before, two after and so on. Other seasons start at the same number. */
    private boolean search(String words,String[] parts,int s,int n){
        String best=null;
        for(int each:seasons(s)){
            int[] at=starts(each);int total=at.length-1;
            if(total<1)continue;
            int middle=Math.min(Math.max(1,n),total);
            for(int step=0;step<=total*2;step++){
                int e=middle+((step&1)==1?(step+1)/2:-step/2);
                if(e<1||e>total||at[e]-1<=at[e-1])continue;
                append(name,names,at[e-1],at[e]-1);
                if(generic(name)||same(show)||same(original)||!seen(words,parts))continue;
                // "The Storm, Part Two" beats "The Storm". Otherwise the nearest episode wins.
                if(best!=null&&(name.length()<=best.length()||name.indexOf(best)<0))continue;
                best=name.toString();season0=each;episode0=e;
            }
        }
        return best!=null;
    }
    private boolean same(String other){return other.contentEquals(name);}
}
