/* The configuration of Mac OS X's own OpenSSL for i386: programs hold some of these structures themselves. */
#ifndef S32_OPENSSLCONF_H
#define S32_OPENSSLCONF_H

#define OPENSSL_SYSNAME_MACOSX
#define OPENSSL_THREADS
#define OPENSSL_NO_ASM
#define OPENSSL_NO_CAMELLIA
#define OPENSSL_NO_CAPIENG
#define OPENSSL_NO_CMS
#define OPENSSL_NO_GMP
#define OPENSSL_NO_IDEA
#define OPENSSL_NO_JPAKE
#define OPENSSL_NO_KRB5
#define OPENSSL_NO_RFC3779
#define OPENSSL_NO_STATIC_ENGINE

#define OPENSSLDIR "/private/etc/ssl"
#define ENGINESDIR "/usr/lib/openssl/engines"
#define OPENSSL_UNISTD <unistd.h>

#define IDEA_INT unsigned int
#define MD2_INT unsigned int
#define RC2_INT unsigned int
#define RC4_INT unsigned char
#define RC4_CHUNK unsigned long
#define DES_LONG unsigned long
#define DES_UNROLL
#define BF_PTR
#define BN_LLONG
#define THIRTY_TWO_BIT

#endif
