import java.lang.foreign.*;
import java.nio.file.Path;
public class Pcm {
    public static void main(String[] args) throws Throwable {
        try (Arena arena = Arena.ofConfined()) {
            var ints = ValueLayout.JAVA_INT;
            var lookup = SymbolLookup.libraryLookup(Path.of(args[0]), arena);
            var fn = Linker.nativeLinker().downcallHandle(lookup.find("pcm_gain").orElseThrow(),
                FunctionDescriptor.of(ints, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ints, ints));
            var a = arena.allocate(1026L * 4, 4);
            var view = a.asSlice(4);
            long samples=0,clipped=0,digest=0;
            for(int r=0;r<2048;r++) {
                int n = r%3==0 ? 64 : r%3==1 ? 257 : 1024;
                a.setAtIndex(ints,0,-919191); a.setAtIndex(ints,n+1,818181);
                for(int i=0;i<n;i++) a.setAtIndex(ints,i+1,(r*71+i*311)%65536-32768);
                clipped += Integer.toUnsignedLong((int)fn.invokeExact(view,(long)n,385,-911));
                if(a.getAtIndex(ints,0)!=-919191 || a.getAtIndex(ints,n+1)!=818181)
                    throw new AssertionError("sentinel corruption");
                for(int i=0;i<n;i++) digest=(digest*131+a.getAtIndex(ints,i+1)+32768)%1000003;
                samples+=n;
            }
            System.out.println(samples+" "+clipped+" "+digest);
        }
    }
}
