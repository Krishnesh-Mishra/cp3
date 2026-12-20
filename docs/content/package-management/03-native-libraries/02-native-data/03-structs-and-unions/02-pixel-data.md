---
title: "Images and byte fields"
---

## Reading a pixel array

```c
typedef struct Image {
    unsigned char *data;
    size_t size;
    int width;
    int height;
} Image;

Image load_image(void);
```

`width` and `height` give the dimensions of the image in pixels. `data` points at the first byte. In this SDK `size` gives the number of readable and writable bytes. A pixel may occupy several bytes, and a row may contain padding, so multiplying the dimensions alone may give an incorrect length.

```ts
const image = sdk.load_image();
const pixels = image.data.asArray(image.size);
if (pixels.length > 0) {
  const intensity: u8 = 255;
  pixels[0] = intensity;
}
console.log(image.width, image.height, pixels.length);
```

The type of a pixel **byte** is `u8`. The code changes the first byte, whose meaning depends on the image format. Check the channel order and row layout in the SDK manual. Finish using `pixels` before the library releases the data, even if `image` itself is still in scope.

## Passing an image from CP3

```c
/**
 * @cp3 buffer_record
 * @cp3 copy_buffer
 */
const unsigned char *image_crop(const Image *image, size_t *length);
```

```ts
const source = Buffer.from("WXYZ");
const cropped = sdk.image_crop({ data: source, width: 2, height: 1 });
```

Two independent rules apply here.

1. `buffer_record` lets a function borrow an inline record during the call. Its fields include a byte pointer `data`, a `size_t size` and supported scalar fields. The binding derives `size` from the supplied buffer view.
2. `copy_buffer` identifies a returned byte pointer with a length written through the last parameter. The source bytes must remain readable after the native function returns, long enough to make the copy. `cropped` is then an independent CP3 buffer.

The library must finish with the temporary record by the end of the call and immediate copy. If the library requires the caller to free the source allocation, use an adapter that performs that release.

## An array at the end of a record

A **flexible array member** appears last in a C record and has no fixed size in the declaration. Here the library allocates enough space for the actual packet.

```c
struct Packet { size_t size; unsigned char bytes[]; };
struct Packet *make_packet(const unsigned char *data, size_t size);
void close_packet(struct Packet *packet);
```

```ts
const packet = sdk.make_packet(Buffer.from("ABC"));
if (!packet.isNull()) {
  try {
    const bytes = packet.bytes.asArray(packet.size);
    console.log(bytes.length, bytes[0]); // 3 65
  } finally {
    sdk.close_packet(packet);
  }
}
```

`packet.size` gives the bound for the trailing byte array. Releasing the packet also invalidates the view of its bytes.

## Next step

[Tagged and untagged unions](./03-unions.md) — Determine which member of a union to read.
