const text = "abcde01234".repeat(1024);
let checksum = 0;
for (let i = 0; i < 1_000_000; i++) {
    const start = i % 127;
    const end = 2048 + i % 251;
    checksum += text.slice(start, end).length;
    checksum += text.substring(end, start).length;
}
console.log(checksum);
