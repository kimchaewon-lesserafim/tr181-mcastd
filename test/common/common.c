/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2024 SoftAtHome
**
** Redistribution and use in source and binary forms, with or
** without modification, are permitted provided that the following
** conditions are met:
**
** 1. Redistributions of source code must retain the above copyright
** notice, this list of conditions and the following disclaimer.
**
** 2. Redistributions in binary form must reproduce the above
** copyright notice, this list of conditions and the following
** disclaimer in the documentation and/or other materials provided
** with the distribution.
**
** Subject to the terms and conditions of this license, each
** copyright holder and contributor hereby grants to those receiving
** rights under this license a perpetual, worldwide, non-exclusive,
** no-charge, royalty-free, irrevocable (except for failure to
** satisfy the conditions of this license) patent license to make,
** have made, use, offer to sell, sell, import, and otherwise
** transfer this software, where such license applies only to those
** patent claims, already acquired or hereafter acquired, licensable
** by such copyright holder or contributor that are necessarily
** infringed by:
**
** (a) their Contribution(s) (the licensed copyrights of copyright
** holders and non-copyrightable additions of contributors, in
** source or binary form) alone; or
**
** (b) combination of their Contribution(s) with the work of
** authorship to which such Contribution(s) was added by such
** copyright holder or contributor, if, at the time the Contribution
** is added, such addition causes such combination to be necessarily
** infringed. The patent license shall not apply to any other
** combinations which include the Contribution.
**
** Except as expressly stated above, no rights or licenses from any
** copyright holder or contributor is granted under this license,
** whether expressly, by implication, estoppel or otherwise.
**
** DISCLAIMER
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND
** CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES,
** INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
** MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR
** CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
** SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
** LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF
** USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
** AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
** LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
** ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
** POSSIBILITY OF SUCH DAMAGE.
**
****************************************************************************/
#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <cmocka.h>
#include <stdlib.h>
#include <stdio.h>


#include <amxc/amxc_macros.h>

#include <amxut/amxut_bus.h>
#include <amxut/amxut_dm.h>


#include "common.h"

#include "../../include/mcastd/user/plugin.h"
#include "../../include/mcastd/common/netlink.h"



int test_setup(void** state) {
    amxo_parser_t* parser = NULL;

    amxut_bus_setup(state);

    parser = amxut_bus_parser();

    amxo_resolver_ftab_add(parser, "opt_notif_enable_changed", AMXO_FUNC(_opt_notif_enable_changed));
    amxo_resolver_ftab_add(parser, "tuner_changed", AMXO_FUNC(_tuner_changed));
    amxo_resolver_ftab_add(parser, "intf_changed", AMXO_FUNC(_intf_changed));
    amxo_resolver_ftab_add(parser, "reconfigure", AMXO_FUNC(_reconfigure));
    amxo_resolver_ftab_add(parser, "snoop", AMXO_FUNC(mcastd_defaultExec));
    amxo_resolver_ftab_add(parser, "getIface", AMXO_FUNC(mcastd_defaultExec));
    amxo_resolver_ftab_add(parser, "getGroups", AMXO_FUNC(mcastd_defaultExec));
    amxo_resolver_ftab_add(parser, "getMGroups", AMXO_FUNC(mcastd_defaultExec));

    amxut_dm_load_odl("../../odl/mcastd_definition.odl");
    amxut_dm_load_odl("../common/odl/mcastd_extra.odl");
    amxut_dm_load_odl("../common/odl/mcastd_defaults.odl");

    // One call for each object in the datamodel during reconfigure
    expect_value_count(__wrap_sendto, ((struct nlmsghdr*) buf)->nlmsg_type, MCASTDNL_TYPE_NEWOBJ, 7);

    // One call for each update after netmodel query (5 for lan & 4 for wan)
    expect_value_count(__wrap_sendto, ((struct nlmsghdr*) buf)->nlmsg_type, MCASTDNL_TYPE_NEWOBJ, 9);

    expect_value_count(__wrap_mcastdnl_join, group, MCASTDNL_GROUP_AMX_ALWAYS, 1);
    expect_value_count(__wrap_mcastdnl_leave, group, MCASTDNL_GROUP_AMX_OPTIONAL, 1);
    expect_string_count(__wrap_mcastd_shprintf, cmd, "ebtables -t nat -I PREROUTING -i port1_Name -p 0x800 --ip-proto igmp -j DROP", 1);
    expect_string_count(__wrap_mcastd_shprintf, cmd, "ebtables -t nat -I PREROUTING -i port2_Name -p 0x800 --ip-proto igmp -j DROP", 1);
    expect_string_count(__wrap_mcastd_shprintf, cmd, "iptables -t mangle -A mcastd_pre -j SNOOP -p igmp -i LANDummyIntf -w", 1);

    assert_int_equal(_main(0, amxut_bus_dm(), parser), 0);
    amxut_bus_handle_events();
    return 0;
}

int test_teardown(void** state) {
    expect_value_count(__wrap_sendto, ((struct nlmsghdr*) buf)->nlmsg_type, MCASTDNL_TYPE_DELOBJ, 7);
    expect_string_count(__wrap_mcastd_shprintf, cmd, "ebtables -t nat -D PREROUTING -i port1_Name -p 0x800 --ip-proto igmp -j DROP", 1);
    expect_string_count(__wrap_mcastd_shprintf, cmd, "ebtables -t nat -D PREROUTING -i port2_Name -p 0x800 --ip-proto igmp -j DROP", 1);
    expect_string_count(__wrap_mcastd_shprintf, cmd, "iptables -t mangle -D mcastd_pre -j SNOOP -p igmp -i LANDummyIntf -w", 1);
    assert_int_equal(_main(1, amxut_bus_dm(), NULL), 0);
    amxut_bus_teardown(state);
    return 0;
}
