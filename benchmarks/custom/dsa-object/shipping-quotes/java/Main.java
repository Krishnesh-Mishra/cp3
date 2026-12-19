public class Main {
    record Rate(int cents) {}
    record Route(int base, Rate extra) {}
    static int surcharge(Rate r) { return r == null ? 0 : r.cents(); }
    public static void main(String[] args) {
        Rate[] rates = new Rate[41];
        for (int k = 0; k < 41; ++k) rates[k] = new Rate(15 + k * 13 % 97);
        Route[] routes = new Route[32768];
        for (int i = 0; i < routes.length; ++i)
            routes[i] = new Route(125 + i * 17 % 600, i % 4 == 0 ? null : rates[i * 11 % 41]);
        long total = 0;
        for (int day = 0; day < 80; ++day) {
            for (int q = 0; q < routes.length; ++q) {
                Route r = routes[(q * 257 + day * 19) % routes.length];
                total += (r.base() + surcharge(r.extra())) * (1 + (q + day) % 7);
            }
        }
        System.out.println(total);
    }
}
