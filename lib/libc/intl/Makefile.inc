# The gettext family (POSIX <libintl.h>), in libc since POSIX.1-2024
# requires it there; libintl remains as an empty library.

.PATH: ${.CURDIR}/intl

SRCS+=	gettext.c gettext_dummy.c gettext_iconv.c plural_parser.c strhash.c \
	sysdep.c textdomain.c
CPPFLAGS.gettext.c+=	-I${.CURDIR}/locale
CPPFLAGS+=	-I${.CURDIR}/intl

MAN+=	gettext.3
MLINKS+=gettext.3 dgettext.3 gettext.3 dcgettext.3 \
	gettext.3 ngettext.3 gettext.3 dngettext.3 \
	gettext.3 dcngettext.3 gettext.3 textdomain.3 \
	gettext.3 bindtextdomain.3 gettext.3 bind_textdomain_codeset.3 \
	gettext.3 gettext_l.3 gettext.3 dgettext_l.3 \
	gettext.3 dcgettext_l.3 gettext.3 ngettext_l.3 \
	gettext.3 dngettext_l.3 gettext.3 dcngettext_l.3
