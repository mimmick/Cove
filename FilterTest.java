import java.nio.file.*;import java.nio.charset.StandardCharsets;import java.io.IOException;
class FilterTest {
 static byte[] parse(byte[] text)throws IOException{
                String data=new String(text,StandardCharsets.UTF_8);
                if(!data.startsWith("# Title: Online Malicious Domains"))throw new IOException("Wrong domain list");
                java.util.regex.Pattern domain=java.util.regex.Pattern.compile("[a-zA-Z0-9-]{1,63}(?:\\.[a-zA-Z0-9-]{1,63})+");
                StringBuilder rules=new StringBuilder("! URLhaus domains\n");
                int count=0;
                for(String line:data.split("\n")){
                    String host=line.trim();
                    if(host.length()>253||!domain.matcher(host).matches())continue;
                    rules.append("||").append(host).append("^\n");count++;
                }
                if(count<10)throw new IOException("Incomplete domain list");
                text=rules.toString().getBytes(StandardCharsets.UTF_8);

 return text;
 }
 public static void main(String[] args)throws Exception{
  Files.write(Path.of("java.txt"),parse(Files.readAllBytes(Path.of("domains"))));
  for(String bad:new String[]{"<html>Login","# Title: Online Malicious Domains\nbad.test\n"}){try{parse(bad.getBytes());throw new AssertionError();}catch(IOException ok){}}
 }
}