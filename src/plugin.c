/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2023 SoftAtHome
**
** Redistribution and use in source and binary forms, with or without modification,
** are permitted provided that the following conditions are met:
**
** 1. Redistributions of source code must retain the above copyright notice,
** this list of conditions and the following disclaimer.
**
** 2. Redistributions in binary form must reproduce the above copyright notice,
** this list of conditions and the following disclaimer in the documentation
** and/or other materials provided with the distribution.
**
** Subject to the terms and conditions of this license, each copyright holder
** and contributor hereby grants to those receiving rights under this license
** a perpetual, worldwide, non-exclusive, no-charge, royalty-free, irrevocable
** (except for failure to satisfy the conditions of this license) patent license
** to make, have made, use, offer to sell, sell, import, and otherwise transfer
** this software, where such license applies only to those patent claims, already
** acquired or hereafter acquired, licensable by such copyright holder or contributor
** that are necessarily infringed by:
**
** (a) their Contribution(s) (the licensed copyrights of copyright holders and
** non-copyrightable additions of contributors, in source or binary form) alone;
** or
**
** (b) combination of their Contribution(s) with the work of authorship to which
** such Contribution(s) was added by such copyright holder or contributor, if,
** at the time the Contribution is added, such addition causes such combination
** to be necessarily infringed. The patent license shall not apply to any other
** combinations which include the Contribution.
**
** Except as expressly stated above, no rights or licenses from any copyright
** holder or contributor is granted under this license, whether expressly, by
** implication, estoppel or otherwise.
**
** DISCLAIMER
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
** AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
** IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
** ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR CONTRIBUTORS BE
** LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
** DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
** SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
** CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
** OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE
** USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
**
****************************************************************************/

#define _GNU_SOURCE
#include <stdlib.h>
#include <stdint.h>
#include <sys/types.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <dlfcn.h>
#include <sys/wait.h>
#include <signal.h>

#include <amxc/amxc.h>
#include <amxc/amxc_macros.h>
#include <amxp/amxp.h>
#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>
#include <amxd/amxd_object_event.h>
#include <amxd/amxd_transaction.h>
#include <amxo/amxo.h>
#include <debug/sahtrace.h>
#include <debug/sahtrace_macros.h>

#include <mcastd/common/kamx.h>
#include <mcastd/user/kvariant.h>
#include <mcastd/user/netlink.h>
#include <mcastd/user/plugin.h>
#include <mcastd/user/fcall.h>

#define ME "core"
#define MCASTD_LIB_DIR "/usr/lib/mcastd-ext/"

static amxd_dm_t* dmref = NULL;
static amxo_parser_t* parserref = NULL;

typedef struct {
    amxc_llist_it_t it;
    const char* path;
    mcastd_objectHandler handle;
} mcastd_objh_t;
static amxc_llist_t mcastd_objhWrite = {NULL, NULL};
static amxc_llist_t mcastd_objhDel = {NULL, NULL};

typedef struct {
    amxc_llist_it_t it;
    const char* path;
    uint32_t type;
    mcastd_notifyHandler handle;
} mcastd_noth_t;
static amxc_llist_t mcastd_noth = {NULL, NULL};

typedef struct {
    amxc_llist_it_t it;
    void* key;
    void* data;
} mcastd_userdata_t;

typedef struct {
    amxc_llist_t userdata;
} mcastd_object_t;

typedef struct {
    amxc_llist_it_t it;
    void* handle;
} mcastd_plugin_t;
static amxc_llist_t mcastd_plugins = {NULL, NULL};

amxd_dm_t* get_dm(void) {
    return dmref;
}

static amxo_parser_t* get_parser(void) {
    return parserref;
}

/**
 * Run a command.
 *
 * @param[in] format: pass the command in a printf() like format (That's the
 *                    only reason why this function has 'printf' in its name).
 *
 * @attention The function logs an error if the exit status of the command is
 *            not 0. Hence you should only call this function for commands
 *            whose expected exit status is 0 upon success.
 */
void mcastd_shprintf(const char* format, ...) {
    va_list args;
    va_start(args, format);
    static char cmdbuf[512];
    vsnprintf(cmdbuf, 512, format, args);
    va_end(args);

    pid_t pid = fork();
    if(pid > 0) {

        /* parent */
        int wstatus = 0;
        if(waitpid(pid, &wstatus, 0) == -1) {
            SAH_TRACE_ERROR("waitpid() failed: %m");
        } else if(WIFEXITED(wstatus)) {
            const int rc = WEXITSTATUS(wstatus);
            if(rc != 0) {
                SAH_TRACE_ERROR("'%s' failed with rc=%d", cmdbuf, rc);
            }
        } else if(WIFSIGNALED(wstatus)) {
            SAH_TRACE_ERROR("'%s' failed: killed by signal %d", cmdbuf,
                            WTERMSIG(wstatus));
        }

    } else if(pid == 0) {

        /* child */
        sigset_t sigset;
        sigemptyset(&sigset);
        sigprocmask(SIG_SETMASK, &sigset, NULL);

        SAH_TRACEZ_INFO(ME, "execl(%s)", cmdbuf);
        execl("/bin/sh", "/bin/sh", "-c", cmdbuf, NULL);
        /**
         * execl() only returns if the execl() itself fails. If execl()
         * successfully launches the command, but the command itself fails,
         * execl() does not return.
         */
        SAH_TRACE_ERROR("execl(%s) failed: %m", cmdbuf);
        exit(-1);
    } else {
        SAH_TRACE_ERROR("fork failed: %m");
        SAH_TRACE_ERROR("=> unable to run: '%s'", cmdbuf);
    }
}

static bool mcastd_pathMatch(const char* pattern, const char* path) {
    for(; *pattern || *path; pattern++, path++) {
        if(*pattern == '*') {
            while(*path && *path != '.') {
                path++;
            }
            path--;
        } else if(*pattern != *path) {
            return false;
        }
    }
    return true;
}

static void mcastd_addObjectHandler(amxc_llist_t* list,
                                    const char* path, mcastd_objectHandler handle) {
    mcastd_objh_t* objh = calloc(1, sizeof(mcastd_objh_t));
    if(!objh) {
        SAH_TRACE_ERROR("calloc() failed");
        return;
    }
    objh->path = path;
    objh->handle = handle;
    amxc_llist_append(list, &objh->it);
}

static void mcastd_delObjectHandler(amxc_llist_t* list,
                                    const char* path, mcastd_objectHandler handle) {
    mcastd_objh_t* objh;
    for(objh = (mcastd_objh_t*) amxc_llist_get_first(list); objh;
        objh = (mcastd_objh_t*) amxc_llist_it_get_next(&objh->it)) {
        if(!strcmp(path, objh->path) && (handle == objh->handle)) {
            break;
        }
    }
    if(!objh) {
        return;
    }
    amxc_llist_it_take(&objh->it);
    free(objh);
}

void mcastd_addObjectWriteHandler(const char* path, mcastd_objectHandler handle) {
    mcastd_addObjectHandler(&mcastd_objhWrite, path, handle);
}

void mcastd_delObjectWriteHandler(const char* path, mcastd_objectHandler handle) {
    mcastd_delObjectHandler(&mcastd_objhWrite, path, handle);
}

void mcastd_addObjectDelHandler(const char* path, mcastd_objectHandler handle) {
    mcastd_addObjectHandler(&mcastd_objhDel, path, handle);
}

void mcastd_delObjectDelHandler(const char* path, mcastd_objectHandler handle) {
    mcastd_delObjectHandler(&mcastd_objhDel, path, handle);
}

void mcastd_addObjectUserData(amxd_object_t* object, void* key, void* data) {
    mcastd_object_t* obj = (mcastd_object_t*) object->priv;
    if(!obj) {
        obj = (mcastd_object_t*) calloc(1, sizeof(mcastd_object_t));
        if(!obj) {
            SAH_TRACE_ERROR("calloc failed");
            return;
        }
        object->priv = obj;
    }
    mcastd_userdata_t* userdata = calloc(1, sizeof(mcastd_userdata_t));
    if(!userdata) {
        SAH_TRACE_ERROR("calloc failed");
        return;
    }
    userdata->key = key;
    userdata->data = data;
    amxc_llist_append(&obj->userdata, &userdata->it);
}

void mcastd_delObjectUserData(amxd_object_t* object, void* key) {
    mcastd_object_t* obj = (mcastd_object_t*) object->priv;
    if(!obj) {
        return;
    }
    mcastd_userdata_t* userdata;
    for(userdata = (mcastd_userdata_t*) amxc_llist_get_first(&obj->userdata);
        userdata;
        userdata = (mcastd_userdata_t*)
            amxc_llist_it_get_next(&userdata->it)) {
        if(userdata->key == key) {
            break;
        }
    }
    if(!userdata) {
        return;
    }
    amxc_llist_it_take(&userdata->it);
    free(userdata);
}

void* mcastd_getObjectUserData(amxd_object_t* object, void* key) {
    mcastd_object_t* obj = (mcastd_object_t*) object->priv;
    if(!obj) {
        return NULL;
    }
    mcastd_userdata_t* userdata;
    for(userdata = (mcastd_userdata_t*) amxc_llist_get_first(&obj->userdata);
        userdata;
        userdata = (mcastd_userdata_t*)
            amxc_llist_it_get_next(&userdata->it)) {
        if(userdata->key == key) {
            return userdata->data;
        }
    }
    return NULL;
}


static int mcastdnl_handleObj(struct nlmsghdr* nlh) {
    amxd_status_t status = amxd_status_unknown_error;
    amxd_trans_t trans;
    amxd_trans_init(&trans);
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);
    if(kamx_sanity_check(nlh)) {
        SAH_TRACE_WARNING("Received short or invalid message");
        amxd_trans_clean(&trans);
        return 0;
    }
    struct kvar* v0 = NLMSG_DATA(nlh), * v1;
    v1 = kvar_list_val(v0, KAMX_OBJECT_PROPERTY_PATH);
    char* path = kvar_string_val(v1);
    if(!path) {
        SAH_TRACE_WARNING("Object message has no path");
        amxd_trans_clean(&trans);
        return 0;
    }
    amxd_object_t* object;
    object = amxd_dm_findf(get_dm(), "%s", path);
    if(object || (nlh->nlmsg_type != MCASTDNL_TYPE_NEWOBJ)) {
        if(nlh->nlmsg_type == MCASTDNL_TYPE_NEWOBJ) {
            amxd_trans_select_object(&trans, object); // in case NEWOBJ
        }
        goto skip_create;
    }
    char* key = strrchr(path, '.');
    if(!key) {
        goto skip_create;
    }
    *key++ = '\0';
    object = amxd_dm_findf(get_dm(), "%s", path);
    if(!object) {
        goto skip_create;
    }
    amxd_trans_select_object(&trans, object);
    amxd_trans_add_inst(&trans, 0, key);
skip_create:
    if(!object) {
        SAH_TRACE_WARNING("Object %s not found", path);
        amxd_trans_clean(&trans);
        return 0;
    }
    if(nlh->nlmsg_type == MCASTDNL_TYPE_DELOBJ) {
        amxd_trans_select_object(&trans, amxd_object_get_parent(object));
        amxd_trans_del_inst(&trans, 0, amxd_object_get_name(object, AMXD_OBJECT_NAMED));
        char* tmp = amxd_object_get_path(amxd_object_get_parent(object), AMXD_OBJECT_NAMED);
        free(tmp);
        goto skip_params;
    }
    v1 = kvar_list_val(v0, KAMX_OBJECT_PROPERTY_PARAMS);
    int i;
    amxc_var_t variant;
    amxc_var_init(&variant);
    for(i = 0; i < kvar_map_count(v1); i++) {
        kvar2variant(&variant, kvar_map_val(v1, i));
        amxd_trans_set_param(&trans, kvar_map_key(v1, i), &variant);
    }
    amxc_var_clean(&variant);
skip_params:
    status = amxd_trans_apply(&trans, get_dm());
    if(status != amxd_status_ok) {
        SAH_TRACE_ERROR("Transaction failed: %d", status);
    }
    amxd_trans_clean(&trans);
    return 0;
}

static int mcastdnl_handleNotify(struct nlmsghdr* nlh) {
    if(kamx_sanity_check(nlh)) {
        SAH_TRACE_WARNING("Received short or invalid message");
        return 0;
    }
    // build notification
    struct kvar* v0 = NLMSG_DATA(nlh), * v1;
    v1 = kvar_list_val(v0, KAMX_NOTIFY_PROPERTY_TYPE);
    uint32_t type = kvar_uint_val(v1);
    v1 = kvar_list_val(v0, KAMX_NOTIFY_PROPERTY_PATH);
    char* path = kvar_string_val(v1);
    v1 = kvar_list_val(v0, KAMX_NOTIFY_PROPERTY_NAME);
    char* name = kvar_string_val(v1);
    if(!type) {
        SAH_TRACE_WARNING("Notification has no type");
        return 0;
    }
    amxc_var_t notification;
    amxc_var_init(&notification);
    amxc_var_set_type(&notification, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(uint32_t, &notification, "type", type);
    amxc_var_add_key(cstring_t, &notification, "path", path);
    amxc_var_add_key(cstring_t, &notification, "name", name);
    v1 = kvar_list_val(v0, KAMX_NOTIFY_PROPERTY_PARAMS);
    int i;
    amxc_var_t* par = amxc_var_add_key(amxc_htable_t, &notification, "parameters", NULL);
    amxc_var_t variant;
    amxc_var_init(&variant);
    for(i = 0; i < kvar_map_count(v1); i++) {
        kvar2variant(amxc_var_add_new_key(par, kvar_map_key(v1, i)), kvar_map_val(v1, i));
    }
    amxc_var_clean(&variant);

    // distribute to local subscribers
    mcastd_noth_t* noth;
    for(noth = (mcastd_noth_t*) amxc_llist_get_first(&mcastd_noth); noth;
        noth = (mcastd_noth_t*) amxc_llist_it_get_next(&noth->it)) {
        if(!mcastd_pathMatch(noth->path, path? :"")) {
            continue;
        }
        if(noth->type != type) {
            continue;
        }
        noth->handle(&notification);
    }

    // distribute to remote subscribers
    amxd_object_t* object = amxd_dm_findf(get_dm(), "MCASTD");
    amxd_object_send_signal(object, "mcastd", &notification, false);
    amxc_var_clean(&notification);

    return 0;
}

static int mcastdnl_print(FILE* out, struct nlmsghdr* nlh) {
    switch(nlh->nlmsg_type) {
    case MCASTDNL_TYPE_NEWOBJ: fprintf(out, "NEWOBJ "); break;
    case MCASTDNL_TYPE_DELOBJ: fprintf(out, "DELOBJ "); break;
    case MCASTDNL_TYPE_NOTIFY: fprintf(out, "NOTIFY "); break;
    default:
        fprintf(out, "UNKNOWN<%d> ", nlh->nlmsg_type);
        break;
    }
    if(kamx_sanity_check(nlh)) {
        fprintf(out, "<<short or invalid message>>");
        return 0;
    }
    amxc_var_t variant;
    amxc_var_init(&variant);
    kvar2variant(&variant, NLMSG_DATA(nlh));
    amxc_var_dump_stream(&variant, out);
    amxc_var_clean(&variant);
    return 0;
}

static void pushObject(amxd_object_t* object, __u16 type) {
    struct kvarbuf buf = {
        .data = { .ptr = NLMSG_DATA(mcastdnl_sendinit()) },
        .size = MCASTD_MAXNLMSGPAYLOAD
    };
    struct kvar* v0 = buf.data.var, * v1, * v2;
    kvar_list_init(&buf, v0, KAMX_OBJECT_PROPERTY_COUNT);
    char* path = amxd_object_get_path(object, AMXD_OBJECT_NAMED);
    kvar_list_edit(&buf, v0, KAMX_OBJECT_PROPERTY_PATH, &v1);
    kvar_string_set(&buf, v1, path? :"");
    free(path);
    path = NULL;
    kvar_list_done(&buf, v0, KAMX_OBJECT_PROPERTY_PATH);
    if(type == MCASTDNL_TYPE_DELOBJ) {
        goto skip_params;
    }

    amxc_var_t params;
    amxc_var_init(&params);
    amxd_object_get_params(object, &params, amxd_dm_access_private);
    const amxc_htable_t* map = amxc_var_constcast(amxc_htable_t, &params);
    int i = 0, paramcount = amxc_htable_size(map);
    kvar_list_edit(&buf, v0, KAMX_OBJECT_PROPERTY_PARAMS, &v1);
    kvar_map_init(&buf, v1, paramcount);
    amxc_var_for_each(parameter, &params) {
        kvar_map_edit(&buf, v1, i,
                      amxc_var_key(parameter), &v2);
        variant2kvar(&buf, v2, parameter);
        kvar_map_done(&buf, v1, i);
        i++;
    }
    kvar_list_done(&buf, v0, KAMX_OBJECT_PROPERTY_PARAMS);
    amxc_var_clean(&params);

skip_params:
    mcastdnl_send(type, KVAR_LENGTH(v0));
}

static void handleObject(amxd_object_t* object, amxc_llist_t* list) {
    char* path = amxd_object_get_path(object, AMXD_OBJECT_NAMED);
    mcastd_objh_t* h;
    for(h = (mcastd_objh_t*) amxc_llist_get_first(list); h;
        h = (mcastd_objh_t*) amxc_llist_it_get_next(&h->it)) {
        if(!mcastd_pathMatch(h->path, path? :"")) {
            continue;
        }
        h->handle(object);
    }
    free(path);
}

static amxd_status_t mcastd_writeObject(amxd_object_t* object,
                                        UNUSED amxd_param_t* const param,
                                        UNUSED amxd_action_t reason,
                                        UNUSED const amxc_var_t* const args,
                                        UNUSED amxc_var_t* const retval,
                                        UNUSED void* priv) {
    pushObject(object, MCASTDNL_TYPE_NEWOBJ);
    handleObject(object, &mcastd_objhWrite);
    return amxd_status_ok;
}

static amxd_status_t mcastd_delObject(amxd_object_t* object,
                                      UNUSED amxd_param_t* const param,
                                      UNUSED amxd_action_t reason,
                                      UNUSED const amxc_var_t* const args,
                                      UNUSED amxc_var_t* const retval,
                                      UNUSED void* priv) {
    pushObject(object, MCASTDNL_TYPE_DELOBJ);
    handleObject(object, &mcastd_objhDel);
    mcastd_object_t* obj = (mcastd_object_t*) object->priv;
    if(!obj) {
        return amxd_status_ok;
    }
    if(!amxc_llist_is_empty(&obj->userdata)) {
        SAH_TRACE_ERROR("Somebody forgot to clean up his mess!");
    }
    free(obj);
    return amxd_status_ok;
}

static void mcastd_defaultDone(mcastd_fcall_t* fcall) {
    if(mcastd_fcall_state(fcall) == mcastd_fcall_state_canceled) {
        return;
    }
    amxd_status_t status = (mcastd_fcall_error(fcall) != 0) ? amxd_status_unknown_error : amxd_status_ok;

    amxd_function_deferred_done(mcastd_fcall_callid(fcall), status, NULL, mcastd_fcall_retval(fcall));
}

static void mcastd_defaultCancel(UNUSED uint64_t call_id, void* userdata) {
    mcastd_fcall_t* fcall = (mcastd_fcall_t*) userdata;

    mcastd_fcall_cancel(fcall);
}

static amxd_status_t mcastd_defaultExec(amxd_object_t* object,
                                        amxd_function_t* func,
                                        amxc_var_t* args,
                                        amxc_var_t* retval) {
    amxd_status_t status = amxd_status_unknown_error;
    char* path = amxd_object_get_path(object, AMXD_OBJECT_NAMED);
    mcastd_fcall_t* fcall = mcastd_fcall_create(path? :"",
                                                amxd_function_get_name(func),
                                                args, retval, mcastd_defaultDone, NULL);
    free(path);
    if(!fcall) {
        SAH_TRACE_ERROR("mcastd_fcall_create() failed.");
        goto exit;
    }
    status = amxd_function_defer(func, mcastd_fcall_callidref(fcall), retval, mcastd_defaultCancel, fcall);
    if(status == amxd_status_ok) {
        status = amxd_status_deferred;
    } else {
        SAH_TRACE_ERROR("amxd_function_defer() failed.");
    }
exit:
    return status;
}

static void mcastd_reconfigure(amxd_object_t* object, bool handle_object) {
    pushObject(object, MCASTDNL_TYPE_NEWOBJ);
    if(handle_object) {
        handleObject(object, &mcastd_objhWrite);
    }

    amxd_object_for_each(child, it, object) {
        amxd_object_t* obj = amxc_container_of(it, amxd_object_t, it);
        mcastd_reconfigure(obj, handle_object);
    }
    amxd_object_for_each(instance, it, object) {
        amxd_object_t* obj = amxc_container_of(it, amxd_object_t, it);
        mcastd_reconfigure(obj, handle_object);
    }
}

static void mcastd_loadPlugin(const char* name) {
    char* path = NULL;
    if(asprintf(&path, MCASTD_LIB_DIR "%s", name) == -1) {
        SAH_TRACE_ERROR("asprintf() failed");
        goto leave;
    }

    if(strstr(name, ".so")) {
        mcastd_plugin_t* plugin = calloc(1, sizeof(mcastd_plugin_t));
        if(!plugin) {
            SAH_TRACE_ERROR("calloc failed");
            goto leave;
        }
        plugin->handle = dlopen(path, RTLD_NOW);
        if(!plugin->handle) {
            const char* err = dlerror();
            (void) err;
            SAH_TRACE_ERROR("Could not open %s: %s", path, err);
            free(plugin);
            goto leave;
        }
        amxc_llist_append(&mcastd_plugins, &plugin->it);
    }
leave:
    free(path);
}

static void mcastd_setDefaultHandlers(amxd_object_t* object) {
    // write action has been replaced by 'dm:object-changed' event handler
    amxd_object_add_action_cb(object, action_object_destroy, mcastd_delObject, NULL);
    amxd_object_for_each(function, it, object) {
        amxd_function_t* func = amxc_container_of(it, amxd_function_t, it);
        if(func->impl == NULL) {
            amxd_function_set_impl(func, mcastd_defaultExec);
        }
    }
    amxd_object_for_each(instance, it, object) {
        amxd_object_t* obj = amxc_container_of(it, amxd_object_t, it);
        mcastd_setDefaultHandlers(obj);
    }
    amxd_object_for_each(child, it, object) {
        amxd_object_t* obj = amxc_container_of(it, amxd_object_t, it);
        mcastd_setDefaultHandlers(obj);
    }
}

amxd_status_t _reconfigure(amxd_object_t* object,
                           UNUSED amxd_function_t* func,
                           UNUSED amxc_var_t* args,
                           UNUSED amxc_var_t* ret) {
    mcastd_reconfigure(object, false);
    return amxd_status_ok;
}

static void enable_optional_notifications(bool join) {
    if(join) {
        mcastdnl_join(MCASTDNL_GROUP_AMX_OPTIONAL);
    } else {
        mcastdnl_leave(MCASTDNL_GROUP_AMX_OPTIONAL);
    }
}

void _opt_notif_enable_changed(UNUSED const char* const sig_name,
                               const amxc_var_t* const event_data,
                               UNUSED void* const priv) {
    enable_optional_notifications(GETP_BOOL(event_data, "parameters.OptionalNotificationsEnable.to"));
}

static void enable_netlink_trace(bool enable) {
    mcastdnl_trace(enable);
}

void _netlink_trace_enable_changed(UNUSED const char* const sig_name,
                                   const amxc_var_t* const event_data,
                                   UNUSED void* const priv) {
    enable_netlink_trace(GETP_BOOL(event_data, "parameters.NetlinkTraceEnable.to"));
}

void _tuner_changed(UNUSED const char* const sig_name,
                    const amxc_var_t* const event_data,
                    UNUSED void* const priv) {
    amxd_object_t* object = amxd_dm_signal_get_object(get_dm(), event_data);
    mcastd_writeObject(object, NULL, action_invalid, NULL, NULL, NULL);
}

void _intf_changed(UNUSED const char* const sig_name,
                   const amxc_var_t* const event_data,
                   UNUSED void* const priv) {
    amxd_object_t* object = amxd_dm_signal_get_object(get_dm(), event_data);
    mcastd_writeObject(object, NULL, action_invalid, NULL, NULL, NULL);
}

static void mcastdnl_peerRead(UNUSED int fd, UNUSED void* data) {
    mcastdnl_recv(0);
}

static bool plugin_initialize(void) {
    int rv = 0;
    mcastdnl_join(MCASTDNL_GROUP_AMX_ALWAYS);

    amxd_object_t* root = amxd_dm_findf(get_dm(), "MCASTD");
    enable_optional_notifications(amxd_object_get_value(bool, root, "OptionalNotificationsEnable", NULL));
    enable_netlink_trace(amxd_object_get_value(bool, root, "NetlinkTraceEnable", NULL));

    // load extensions
    struct dirent* dirent = NULL;
    DIR* dir = NULL;
    dir = opendir(MCASTD_LIB_DIR);
    if(!dir) {
        SAH_TRACE_ERROR("Failed to open" MCASTD_LIB_DIR);
        goto skip_plugins;
    }
    while((dirent = readdir(dir))) {
        mcastd_loadPlugin(dirent->d_name);
    }
skip_plugins:
    if(dir) {
        closedir(dir);
        dir = NULL;
    }

    // set default handlers
    mcastd_setDefaultHandlers(root);

    rv = amxo_parser_parse_string(get_parser(), "?include '${odl.directory}/${name}.odl':'${odl.dm-defaults}';", amxd_dm_get_root(get_dm()));
    if(rv != 0) {
        SAH_TRACEZ_ERROR(ME, "Parsing Error: %s\n", amxo_parser_get_message(get_parser()));
    }

    // push config to kernel
    mcastd_reconfigure(root, true);

    // register netlink callbacks
    mcastdnl_register(MCASTDNL_TYPE_NEWOBJ, mcastdnl_handleObj,
                      mcastdnl_print, NULL);
    mcastdnl_register(MCASTDNL_TYPE_DELOBJ, mcastdnl_handleObj,
                      mcastdnl_print, NULL);
    mcastdnl_register(MCASTDNL_TYPE_NOTIFY, mcastdnl_handleNotify,
                      mcastdnl_print, NULL);

    amxo_connection_add(get_parser(), mcastdnl_fd(), mcastdnl_peerRead, NULL, AMXO_CUSTOM, NULL);
    return true;
}

static void plugin_cleanup(void) {
    while(!amxc_llist_is_empty(&mcastd_plugins)) {
        mcastd_plugin_t* plugin = (mcastd_plugin_t*) amxc_llist_get_last(&mcastd_plugins);
        amxc_llist_it_take(&plugin->it);
        dlclose(plugin->handle);
        free(plugin);
    }

    mcastdnl_unregister(MCASTDNL_TYPE_NEWOBJ);
    mcastdnl_unregister(MCASTDNL_TYPE_DELOBJ);
    mcastdnl_unregister(MCASTDNL_TYPE_NOTIFY);

    amxo_connection_remove(get_parser(), mcastdnl_fd());
}

int _main(int reason,
          amxd_dm_t* dm,
          amxo_parser_t* parser) {
    switch(reason) {
    case 0:     // START
        dmref = dm;
        parserref = parser;
        plugin_initialize();
        break;
    case 1:     // STOP
        plugin_cleanup();
        dmref = NULL;
        parserref = NULL;
        break;
    default:
        break;
    }

    return 0;
}

