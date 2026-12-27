/* PSX gcc 2.7.2 object layouts, for building src/cxx on a modern compiler.
 *
 * A gcc 2.7.2 pointer to member function is {s16 delta, s16 index, pfn}:
 *   index == 0  null
 *   index <  0  pfn is the function; call it on (char *)this + delta
 *   index >  0  pfn holds the offset of the vtable pointer inside the object;
 *               entry index-1 of that table is {s16 delta, s16, fn}
 * A modern compiler uses {fn, adj}. The C half of the port reads and writes the
 * old layout, so src/cxx typedefs such as TickFn become PsxMember on the host.
 *
 * On i386 SysV, x86-64 and ARM a non-static member function takes `this` as its first
 * argument, so it can be called as, and from, a plain C function.
 *
 * In a 64-bit build pointers in the game's memory are Ptr<T>, 4 bytes (game_ptr.h);
 * pointers64.py puts them in. Tables of functions are the program's own, with whole pointers.
 */
#ifndef PORT_PSX_ABI_HH
#define PORT_PSX_ABI_HH
#if !defined(__i386__) && !defined(__x86_64__) && !defined(__aarch64__)
#error "does a member function take `this` as its first argument here?"
#endif
#include "game_ptr.h"

typedef __SIZE_TYPE__ PsxSize;

#if __SIZEOF_POINTER__ == 4
typedef void *PsxFunction, *PsxTable;
#else
/* What the console's `(s32)pointer` gives. */
inline GameWord PsxAddress(const volatile void *p) { return port_number(p); }

template <class T> struct PsxNotConst { typedef T Type; };
template <class T> struct PsxNotConst<const T> { typedef T Type; };

/* A pointer in the game's memory. */
template <class T> struct Ptr {
    GameWord v;
    Ptr() = default;
    Ptr(T *p) : v(port_number(p)) { }
    template <class U> Ptr(const Ptr<U> &p) : v(p.v) { T *check = (U *)0; (void)check; }
    /* From another type, if a T * can be made of it. A text may be one of char *, as in 1997. */
    template <class U> Ptr(U *p) : v(port_number(p)) { T *check = (typename PsxNotConst<U>::Type *)p; (void)check; }
    operator T *() const { return (T *)port_pointer(v); }
    template <class U> explicit operator U *() const { return (U *)(T *)port_pointer(v); }
    explicit operator int() const { return (int)v; }
    explicit operator unsigned() const { return v; }
    T *operator->() const { return (T *)port_pointer(v); }
    Ptr &operator++() { *this = (T *)*this + 1; return *this; }
    Ptr &operator--() { *this = (T *)*this - 1; return *this; }
    T *operator++(int) { T *p = *this; *this = p + 1; return p; }
    T *operator--(int) { T *p = *this; *this = p - 1; return p; }
    Ptr &operator+=(int n) { *this = (T *)*this + n; return *this; }
    Ptr &operator-=(int n) { *this = (T *)*this - n; return *this; }
};
/* A pointer to a plain function. */
template <class F> struct PtrFn {
    GameWord v;
    PtrFn() = default;
    PtrFn(F f) : v(port_number((void *)f)) { }
    operator F() const { return (F)port_pointer(v); }
};
typedef Ptr<void> PsxFunction, PsxTable;
#endif

struct PsxVtableEntry { short delta, index; void *fn; };

template <class C, class R, class... A> struct PsxMember {
    short delta, index;
    union { PsxFunction fn; short vptrOffset; };

    PsxMember() = default;
    PsxMember(int) : delta(0), index(0), fn((void *)0) { }      /* null */
    template <class D, class S, class... B> PsxMember(S (D::*m)(B...)) {
        struct { void *fn; __PTRDIFF_TYPE__ adj; } host;
        static_assert(sizeof host == sizeof m, "Itanium member pointer");
        __builtin_memcpy(&host, &m, sizeof host);
#if defined(__aarch64__)
        host.adj >>= 1;                     /* its lowest bit says "virtual" there */
#endif
        delta = host.adj;
        index = host.fn ? -1 : 0;
        fn = host.fn;
    }
    template <class D, class S, class... B> PsxMember(const PsxMember<D, S, B...> &m)
        : delta(m.delta), index(m.index), fn(m.fn) { }

    explicit operator bool() const { return index != 0; }
    bool operator==(const PsxMember &m) const {
        return index == m.index && (index == 0 || (delta == m.delta && fn == m.fn));
    }
    bool operator!=(const PsxMember &m) const { return !(*this == m); }

    struct Call {
        void *self; void *fn;
        R operator()(A... a) const { return ((R (*)(void *, A...))fn)(self, a...); }
    };
    Call Bind(void *object) const {
        char *self = (char *)object + delta;
        if (index < 0) return Call{self, fn};
        const PsxVtableEntry *table = (const PsxVtableEntry *)(void *)*(PsxTable *)((char *)object + vptrOffset);
        return Call{self + table[index - 1].delta, table[index - 1].fn};
    }
};

template <class O, class C, class R, class... A>
inline typename PsxMember<C, R, A...>::Call operator->*(O *object, const PsxMember<C, R, A...> &m) {
    return m.Bind(object);
}

/* A virtual call: slots count from 1, entry 0 of a table is unused. */
template <class R, class... A> inline R PsxVcall(void *object, void *vptr, int slot, A... a) {
    const PsxVtableEntry &e = ((const PsxVtableEntry *)vptr)[slot];
    return ((R (*)(void *, A...))e.fn)((char *)object + e.delta, a...);
}

/* `delete p`: through the table when the class has a virtual destructor. */
template <class T> inline auto PsxDeleteImpl(T *p, int) -> decltype(p->v_Delete()) { if (p) p->v_Delete(); }
template <class T> inline void PsxDeleteImpl(T *p, long) { delete p; }
template <class T> inline void PsxDelete(T *p) { PsxDeleteImpl(p, 0); }
#if __SIZEOF_POINTER__ == 8
template <class T> inline void PsxDelete(const Ptr<T> &p) { PsxDeleteImpl((T *)p, 0); }
#endif

struct PsxPlace { };
inline void *operator new(PsxSize, PsxPlace, void *p) { return p; }
#endif
