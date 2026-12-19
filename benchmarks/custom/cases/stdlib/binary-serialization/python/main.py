"""binary-serialization (python entry) -- generate 80,000 records, encode
them two-pass into one exact-size little-endian bytearray with struct,
decode sequentially verifying every field (floats by raw bits), and fold.

Run:   python main.py
Format (LE): u32le count; per record u8 flags (bit0 hasOpt, bits1-3
tagCount), i32le id, f64le score, u16le nameLen + name bytes, per tag
u16le len + bytes, optional f64le optScore.
"""

import struct

RECORDS = 80000
MOD = 1_000_000_007
MOD_SMALL = 1_000_003


def bits_of(x):
    return struct.unpack("<Q", struct.pack("<d", x))[0]


def main():
    records = []
    for i in range(RECORDS):
        score = ((i * 37) % 100000) / 1000.0
        name = f"rec-{i}".encode()
        tags = [f"t{t}".encode() for t in range(i % 5)]
        has_opt = i % 3 == 0
        opt = ((i * 53) % 10000) / 1000.0 if has_opt else 0.0
        records.append((i, score, name, tags, has_opt, opt))

    size = 4
    for (_id, _score, name, tags, has_opt, _opt) in records:
        size += 1 + 4 + 8 + 2 + len(name)
        for tag in tags:
            size += 2 + len(tag)
        if has_opt:
            size += 8

    buf = bytearray(size)
    pos = 0
    struct.pack_into("<I", buf, pos, RECORDS)
    pos += 4
    for (rid, score, name, tags, has_opt, opt) in records:
        flags = (1 if has_opt else 0) | (len(tags) << 1)
        buf[pos] = flags
        pos += 1
        struct.pack_into("<i", buf, pos, rid)
        pos += 4
        struct.pack_into("<d", buf, pos, score)
        pos += 8
        struct.pack_into("<H", buf, pos, len(name))
        pos += 2
        buf[pos:pos + len(name)] = name
        pos += len(name)
        for tag in tags:
            struct.pack_into("<H", buf, pos, len(tag))
            pos += 2
            buf[pos:pos + len(tag)] = tag
            pos += len(tag)
        if has_opt:
            struct.pack_into("<d", buf, pos, opt)
            pos += 8
    assert pos == size

    encoded_length = len(buf)
    id_sum = 0
    bits_fold = 0
    name_hash = 0

    pos = 0
    (count,) = struct.unpack_from("<I", buf, pos)
    pos += 4
    assert count == RECORDS
    for (rid, score, name, tags, has_opt, opt) in records:
        flags = buf[pos]
        pos += 1
        assert flags == ((1 if has_opt else 0) | (len(tags) << 1))
        (did,) = struct.unpack_from("<i", buf, pos)
        pos += 4
        assert did == rid
        id_sum = (id_sum + did) % MOD
        (dscore,) = struct.unpack_from("<d", buf, pos)
        pos += 8
        dbits = bits_of(dscore)
        assert dbits == bits_of(score)
        bits_fold = (bits_fold * 31 + (dbits & 0xFFFFFFFF) % MOD_SMALL
                     + ((dbits >> 32) & 0xFFFFFFFF) % MOD_SMALL) % MOD
        (name_len,) = struct.unpack_from("<H", buf, pos)
        pos += 2
        assert name_len == len(name)
        dname = bytes(buf[pos:pos + name_len])
        pos += name_len
        assert dname == name
        for b in dname:
            name_hash = (name_hash * 31 + b) % MOD_SMALL
        for tag in tags:
            (tag_len,) = struct.unpack_from("<H", buf, pos)
            pos += 2
            assert tag_len == len(tag)
            dtag = bytes(buf[pos:pos + tag_len])
            pos += tag_len
            assert dtag == tag
            for b in dtag:
                name_hash = (name_hash * 31 + b) % MOD_SMALL
        if has_opt:
            (dopt,) = struct.unpack_from("<d", buf, pos)
            pos += 8
            dbits = bits_of(dopt)
            assert dbits == bits_of(opt)
            bits_fold = (bits_fold * 31 + (dbits & 0xFFFFFFFF) % MOD_SMALL
                         + ((dbits >> 32) & 0xFFFFFFFF) % MOD_SMALL) % MOD
    assert pos == encoded_length

    print(encoded_length)
    print(id_sum)
    print(bits_fold)
    print(name_hash)


if __name__ == "__main__":
    main()
