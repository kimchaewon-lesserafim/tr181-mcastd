include ../makefile.inc

SRCDIR = ./
# build destination directories
OBJDIR = ../output/$(MACHINE)

default: all

CFLAGS += -Wall -Wextra -Werror \
          -Wformat=2 -Wshadow -Wwrite-strings -Wredundant-decls \
          -Wmissing-declarations -Wno-attributes -Wno-format-nonliteral \
          -fPIC -g3 -I../include -I../include_priv -I$(STAGINGDIR)/include \
          -DSAHTRACES_ENABLED -DSAHTRACES_LEVEL=500

ifeq ($(CC_NAME),g++)
	CFLAGS += -std=c++2a
else
	CFLAGS += -std=gnu11 -Wstrict-prototypes -Wold-style-definition -Wnested-externs
endif

LDFLAGS += -L. -L$(STAGINGDIR)/lib -L$(STAGINGDIR)/usr/lib \
	-Wl,-rpath-link,$(STAGINGDIR)/lib -Wl,-rpath-link,$(STAGINGDIR)/usr/lib

LIBS = $(OBJDIR)/libmcastd.so $(OBJDIR)/core.so

LDFLAGS-libmcastd.so = -lamxc -lamxd -lamxo -lamxb -lamxp -lsahtrace
LDFLAGS-core.so = -L$(OBJDIR) -lamxc -lamxd -lamxo -lamxb -lamxp -lsahtrace -lmcastd -lnetmodel
SOURCES-libmcastd.so = kvariant.c netlink.c plugin.c fcall.c
SOURCES-core.so = netmodel.c snooper.c
OBJS-libmcastd.so = $(addprefix $(OBJDIR)/,$(notdir $(SOURCES-libmcastd.so:.c=.o)))
OBJS-core.so = $(addprefix $(OBJDIR)/,$(notdir $(SOURCES-core.so:.c=.o)))
OBJS = $(OBJS-libmcastd.so) $(OBJS-core.so)

ifeq ($(CONFIG_SAH_AMX_TR181_MCASTD_CORE_PLUGIN_QUERY_MCAST_IPTV_INTF), y)
CFLAGS += -DQUERY_MCAST_IPTV_INTF
endif

all: $(LIBS)

clean:
	rm -rf ../output/

$(OBJDIR)/%.o: $(SRCDIR)/%.c | $(OBJDIR)/
	$(CC) $(CFLAGS) -c -o $@ $<
	@$(CC) $(CFLAGS) -MM -MP -MT '$(@) $(@:.o=.d)' -MF $(@:.o=.d) $(<)

-include $(OBJS:.o=.d)

$(OBJDIR)/libmcastd.so: $(OBJS-libmcastd.so) | $(OBJDIR)/
	$(CC) $(CFLAGS) -Wl,-soname,libmcastd.so -shared -o $@ $(OBJS-libmcastd.so) $(LDFLAGS) $(LDFLAGS-libmcastd.so)

$(OBJDIR)/core.so: $(OBJS-core.so) | $(OBJDIR)/
	$(CC) $(CFLAGS) -Wl,-soname,core.so -shared -o $@ $(OBJS-core.so) $(LDFLAGS) $(LDFLAGS-core.so)

$(OBJDIR)/:
	$(MKDIR) -p $@

default all clean: FORCE

FORCE:

.PHONY: all clean
