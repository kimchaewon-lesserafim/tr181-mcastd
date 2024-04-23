default: all

CFLAGS += -fPIC -g  -Wall -Wextra -I. -I../include -I$(STAGINGDIR)/include
LDFLAGS += -L. -L$(STAGINGDIR)/lib

LIBS = libxt_SNOOP.so

LDFLAGS-libxt_SNOOP.so = -lxtables
OBJS-libxt_SNOOP.so = libxt_SNOOP.o

libxt_SNOOP.so: $(OBJS-libxt_SNOOP.so)

OBJS = $(OBJS-libxt_SNOOP.so)

all: $(LIBS)

clean:
	rm -f $(LIBS) $(OBJS) $(OBJS:.o=.d)

$(OBJS): %.o: %.c
	$(CC) $(CFLAGS) $(CFLAGS-$@) -o $@ -c $<
	$(CC) $(CFLAGS) $(CFLAGS-$@) -MM -MP -MT '$(@) $(@:.o=.d)' -MF $(@:.o=.d) $<

-include $(OBJS:.o=.d)

$(LIBS):
	$(CC) $(CFLAGS) -Wl,-soname,$@ -shared -o $@ $(OBJS-$@) $(LDFLAGS) $(LDFLAGS-$@)

default all clean: FORCE

FORCE:

.PHONY: all clean