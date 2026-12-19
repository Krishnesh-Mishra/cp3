public class Main {
    public static void main(String[] args) {
        final int n = 4 * 1024 * 1024;
        final byte[] a = new byte[n], b = new byte[n];
        for (int i=0;i<n;i+=127) a[i]=(byte)(1+i/127%251);
        for (int i=0;i<n;i+=131) b[i]=(byte)(1+i/131%249);
        for (int k=0;k<512;++k) {
            final int width=(256+29*k%1024)*1024, pos=37*k%4096, step=1+k*911%65536;
            switch (k%4) {
                case 0: System.arraycopy(a,pos,a,pos+step,width); break;
                case 1: System.arraycopy(b,pos+step,b,pos,width); break;
                case 2: System.arraycopy(a,pos,a,n/2+pos,width); break;
                case 3: System.arraycopy(a,n/2+pos,b,pos,width); break;
            }
            a[k*65537%n]=(byte)(1+k%251);
            b[k*32771%n]=(byte)(1+3*k%249);
        }
        for (byte[] buf : new byte[][] {a,b}) {
            long sum=0;
            for (int i=0;i<n;++i) sum+=(1+i%251)*(buf[i]&255);
            System.out.println(sum);
        }
    }
}
