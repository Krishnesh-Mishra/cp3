const text = "abcde01234".repeat(1024);
let checksum = 0;
for (let i = 0; i < 500_000; i++) {
    const start = i % 127;
    const end = 2048 + i % 251;
    checksum += text.slice(start, end).indexOf("01234");
    checksum += text.substring(end, start).lastIndexOf("abcde");
}
console.log(checksum);
