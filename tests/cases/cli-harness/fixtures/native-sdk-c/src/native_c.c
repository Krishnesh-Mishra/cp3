/* =============================================================================
 * tests/cli/fixtures/native-sdk-c/src/native_c.c
 *
 * A `.c` translation unit handed straight to `native-install`. The parameter
 * named `class` is valid C and invalid C++, so this only binds when `.c`
 * inputs are parsed as C (`-x c`).
 * ============================================================================= */

int demo_c_entry(int class)
{
    return class + 1;
}
