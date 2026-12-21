import com.fasterxml.jackson.databind.ObjectMapper;
import java.nio.file.Files;
import java.nio.file.Path;

public class Main {
    public static void main(String[] args) throws Exception {
        String text = Files.readString(Path.of("sample.json"));
        ObjectMapper mapper = new ObjectMapper();
        System.out.println(mapper.writeValueAsString(mapper.readTree(text)));
    }
}
