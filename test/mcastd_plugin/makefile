include ../test_defines.mk

TARGET = run_test
SOURCES += $(wildcard ./*.c)
OBJECTS = $(addprefix $(OBJDIR)/,$(notdir $(SOURCES:.c=.o)))

WRAP_FUNC=-Wl,--wrap=
MOCK_WRAP=	socket \
			bind \
			sendto \
			mcastdnl_join \
			mcastdnl_leave \
			mcastdnl_recv \
			netmodel_initialize \
			netmodel_closeQuery \
			netmodel_openQuery_getFirstParameter \
			netmodel_openQuery_luckyAddrAddress \
			netmodel_openQuery_luckyIntf \
			netmodel_openQuery_getParameters \
			mcastd_shprintf


LDFLAGS += -g $(addprefix $(WRAP_FUNC),$(MOCK_WRAP))

include ../test_targets.mk