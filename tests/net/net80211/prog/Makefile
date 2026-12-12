# $NetBSD$

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/net/net80211

TESTS_C=	t_crypto
TESTS_C+=	t_wtap
# On the running kernel, with wtap(4) in it.
TESTS_C+=	t_appie

KATDIR!=	cd ${.CURDIR}/../kernspace && ${PRINTOBJDIR}
WTAPDIR!=	cd ${.CURDIR}/../kernspace_wtap && ${PRINTOBJDIR}

CPPFLAGS.t_crypto.c+=	-I${.CURDIR}/../kernspace
LDADD.t_crypto+=	-L${KATDIR}
LDADD.t_crypto+=	-Wl,--whole-archive -lrumpnet_wlan_kat
LDADD.t_crypto+=	-Wl,--no-whole-archive
DPADD.t_crypto+=	${KATDIR}/librumpnet_wlan_kat.a
LDADD.t_crypto+=	-lrumpnet_wlan -lrumpkern_crypto
LDADD.t_crypto+=	-lrumpnet_net -lrumpnet ${LIBRUMPBASE}

CPPFLAGS.t_wtap.c+=	-I${.CURDIR}/../kernspace_wtap
LDADD.t_wtap+=		-L${WTAPDIR}
LDADD.t_wtap+=		-Wl,--whole-archive -lrumpnet_wlan_wtaptest
LDADD.t_wtap+=		-Wl,--no-whole-archive
DPADD.t_wtap+=		${WTAPDIR}/librumpnet_wlan_wtaptest.a
LDADD.t_wtap+=		-lrumpnet_wtap -lrumpnet_wlan -lrumpkern_crypto
LDADD.t_wtap+=		-lrumpnet_net -lrumpnet ${LIBRUMPBASE}

WARNS=		4

.include <bsd.test.mk>
