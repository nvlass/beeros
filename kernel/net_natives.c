/* net_natives.c — beer.net.native: the per-byte hot paths of the network
 * stack, for stacks that opt into them.
 *
 *   (checksum buf off len)        → RFC 1071 Internet checksum (fixnum)
 *   (checksum buf off len init)   → same, with init added in (pseudo-header)
 */

#include <stdint.h>

#include "docs.h"
#include "net_natives.h"
#include "bytebuffer.h"
#include "memory.h"
#include "namespace.h"
#include "native.h"
#include "symbol.h"
#include "value.h"
#include "vm.h"

static void reg(Namespace* ns, const char* name, NativeFn fn) {
    Value f = native_function_new(-1, fn, name);
    namespace_define(ns, symbol_intern(name), f);
    object_release(f);
}

static Value native_checksum(VM* vm, int argc, Value* argv) {
    if ((argc != 3 && argc != 4) || !is_bytebuffer(argv[0]) || !is_fixnum(argv[1])
        || !is_fixnum(argv[2]) || (argc == 4 && !is_fixnum(argv[3]))) {
        vm_error(vm, "checksum: requires (buf off len) or (buf off len init)");
        return VALUE_NIL;
    }
    int64_t off = untag_fixnum(argv[1]), len = untag_fixnum(argv[2]);
    if (off < 0 || len < 0 || (uint64_t)(off + len) > bytebuffer_capacity(argv[0])) {
        vm_error(vm, "checksum: range outside the buffer");
        return VALUE_NIL;
    }
    const uint8_t* p = bytebuffer_data(argv[0]) + off;
    uint64_t sum = argc == 4 ? (uint64_t)untag_fixnum(argv[3]) : 0;
    for (; len > 1; p += 2, len -= 2) sum += (uint32_t)p[0] << 8 | p[1];
    if (len) sum += (uint32_t)p[0] << 8;
    while (sum >> 16) sum = (sum & 0xffff) + (sum >> 16);
    return make_fixnum((int64_t)(~sum & 0xffff));
}

static const NativeDoc beer_net_native_docs[] = {
    { "checksum", "([buf off len] [buf off len init])", "RFC 1071 Internet checksum of len bytes of ByteBuffer buf from off; init (a partial sum, e.g. the pseudo-header) is added in." },
};

void net_register_natives(void) {
    docs_register("beer.net.native", beer_net_native_docs, sizeof beer_net_native_docs / sizeof beer_net_native_docs[0]);
    Namespace* ns = namespace_registry_get_or_create(global_namespace_registry,
                                                     "beer.net.native");
    reg(ns, "checksum", native_checksum);
}
