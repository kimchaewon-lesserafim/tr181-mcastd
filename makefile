include makefile.inc

NOW = $(shell date +"%Y-%m-%d(%H:%M:%S %z)")

# Extra destination directories
PKGDIR = ./output/$(MACHINE)/pkg/

define create_changelog
	@$(ECHO) "Update changelog"
	mv CHANGELOG.md CHANGELOG.md.bak
	head -n 9 CHANGELOG.md.bak > CHANGELOG.md
	$(ECHO) "" >> CHANGELOG.md
	$(ECHO) "## Release $(VERSION) - $(NOW)" >> CHANGELOG.md
	$(ECHO) "" >> CHANGELOG.md
	$(GIT) log --pretty=format:"- %s" $$($(GIT) describe --tags | grep -v "merge" | cut -d'-' -f1)..HEAD  >> CHANGELOG.md
	$(ECHO) "" >> CHANGELOG.md
	tail -n +10 CHANGELOG.md.bak >> CHANGELOG.md
	rm CHANGELOG.md.bak
endef

# targets
all:
	$(MAKE) -C src all

clean:
	$(MAKE) -C src clean

install: all
	$(INSTALL) -D -p -m 0644 output/$(MACHINE)/libmcastd.so $(DEST)/usr/lib/amx/$(COMPONENT)/libmcastd.so
	$(INSTALL) -d -m 0755 $(DEST)/usr/lib
	ln -sfr $(DEST)/usr/lib/amx/$(COMPONENT)/libmcastd.so $(DEST)/usr/lib/libmcastd.so
	$(INSTALL) -D -p -m 0644 output/$(MACHINE)/core.so $(DEST)/usr/lib/mcastd-ext/core.so
	$(INSTALL) -d -m 0755 $(DEST)$(BINDIR)
	ln -sfr $(DEST)$(BINDIR)/amxrt $(DEST)$(BINDIR)/$(COMPONENT)
	$(INSTALL) -d -m 0755 $(DEST)/$(INCLUDEDIR)/mcastd/user
	$(INSTALL) -D -p -m 0644 include/mcastd/user/*.h $(DEST)$(INCLUDEDIR)/mcastd/user/
	$(INSTALL) -D -p -m 0644 include/mcastd/user.h $(DEST)$(INCLUDEDIR)/mcastd/user.h
	$(INSTALL) -d -m 0755 $(DEST)/$(INCLUDEDIR)/mcastd/common
	$(INSTALL) -D -p -m 0644 include/mcastd/common/*.h $(DEST)$(INCLUDEDIR)/mcastd/common/
	$(INSTALL) -D -p -m 0644 odl/mcastd_core-plugin.odl $(DEST)/etc/amx/$(COMPONENT)/mcastd_core-plugin.odl
	$(INSTALL) -D -p -m 0644 odl/mcastd_definition.odl $(DEST)/etc/amx/$(COMPONENT)/mcastd_definition.odl
	$(INSTALL) -d -m 0755 $(DEST)//etc/amx/$(COMPONENT)/defaults.d
	$(foreach odl,$(wildcard odl/defaults.d/*.odl), $(INSTALL) -D -p -m 0644 $(odl) $(DEST)/etc/amx/$(COMPONENT)/defaults.d/;)
	$(INSTALL) -D -p -m 0644 config/mcastd.firewall $(DEST)/etc/amx/tr181-firewall/rules4/mcastd.firewall
	$(INSTALL) -D -p -m 0644 config/mcastd_ipv6.firewall $(DEST)/etc/amx/tr181-firewall/rules6/mcastd_ipv6.firewall
	$(INSTALL) -D -p -m 0755 scripts/mcastd.sh $(DEST)$(INITDIR)/$(COMPONENT)

package: all
	$(INSTALL) -D -p -m 0644 output/$(MACHINE)/libmcastd.so $(PKGDIR)/usr/lib/amx/$(COMPONENT)/libmcastd.so
	$(INSTALL) -d -m 0755 $(PKGDIR)/usr/lib
	ln -sfr $(PKGDIR)/usr/lib/amx/$(COMPONENT)/libmcastd.so $(PKGDIR)/usr/lib/libmcastd.so
	$(INSTALL) -D -p -m 0644 output/$(MACHINE)/core.so $(PKGDIR)/usr/lib/mcastd-ext/core.so
	$(INSTALL) -d -m 0755 $(PKGDIR)$(BINDIR)
	ln -sfr $(PKGDIR)$(BINDIR)/amxrt $(PKGDIR)$(BINDIR)/$(COMPONENT)
	$(INSTALL) -d -m 0755 $(PKGDIR)/$(INCLUDEDIR)/mcastd/user
	$(INSTALL) -D -p -m 0644 include/mcastd/user/*.h $(PKGDIR)$(INCLUDEDIR)/mcastd/user/
	$(INSTALL) -D -p -m 0644 include/mcastd/user.h $(PKGDIR)$(INCLUDEDIR)/mcastd/user.h
	$(INSTALL) -d -m 0755 $(PKGDIR)/$(INCLUDEDIR)/mcastd/common
	$(INSTALL) -D -p -m 0644 include/mcastd/common/*.h $(PKGDIR)$(INCLUDEDIR)/mcastd/common/
	$(INSTALL) -D -p -m 0644 odl/mcastd_core-plugin.odl $(PKGDIR)/etc/amx/$(COMPONENT)/mcastd_core-plugin.odl
	$(INSTALL) -D -p -m 0644 odl/mcastd_definition.odl $(PKGDIR)/etc/amx/$(COMPONENT)/mcastd_definition.odl
	$(INSTALL) -d -m 0755 $(PKGDIR)//etc/amx/$(COMPONENT)/defaults.d
	$(INSTALL) -D -p -m 0644 odl/defaults.d/*.odl $(PKGDIR)/etc/amx/$(COMPONENT)/defaults.d/
	$(INSTALL) -D -p -m 0644 config/mcastd.firewall $(PKGDIR)/etc/amx/tr181-firewall/rules4/mcastd.firewall
	$(INSTALL) -D -p -m 0644 config/mcastd_ipv6.firewall $(PKGDIR)/etc/amx/tr181-firewall/rules6/mcastd_ipv6.firewall
	$(INSTALL) -D -p -m 0755 scripts/mcastd.sh $(PKGDIR)$(INITDIR)/$(COMPONENT)
	cd $(PKGDIR) && $(TAR) -czvf ../$(COMPONENT)-$(VERSION).tar.gz .
	cp $(PKGDIR)../$(COMPONENT)-$(VERSION).tar.gz .
	make -C packages

changelog:
	$(call create_changelog)

doc:
	$(eval ODLFILES += odl/mcastd_definition.odl)

	mkdir -p output/xml
	mkdir -p output/html
	mkdir -p output/confluence
	amxo-cg -Gxml,output/xml/$(COMPONENT).xml $(or $(ODLFILES), "")
	amxo-xml-to -x html -o output-dir=output/html -o title="$(COMPONENT)" -o version=$(VERSION) -o sub-title="Datamodel reference" output/xml/*.xml
	amxo-xml-to -x confluence -o output-dir=output/confluence -o title="$(COMPONENT)" -o version=$(VERSION) -o sub-title="Datamodel reference" output/xml/*.xml

.PHONY: all clean changelog install package doc