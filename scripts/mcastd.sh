#!/bin/sh
[ -f /etc/environment ] && source /etc/environment
ulimit -c ${ULIMIT_CONFIGURATION:-0}
# For process_debug_info
. /usr/lib/amx/scripts/amx_init_functions.sh
# For show_cmd
LIBPATH=/usr/lib/debuginfo
. $LIBPATH/debug_functions.sh

name="tr181-mcastd"
datamodel_root="MCASTD"

# Run scripts starting with 'S' in subfolder of /etc/amx/tr181-mcastd/.
#
# Arguments:
# - name of subfolder. Examples: init.d, debuginfo.
# - target. Examples: start, stop, debuginfo.
# - verbose: 0 or 1. If 1, it logs a message for each script it runs.
run_scripts() {
	local folder
	local target
	local verbose
	folder=$1
	target=$2
	verbose=$3
	if [ -d /etc/amx/tr181-mcastd/$folder ]; then
		for script in /etc/amx/tr181-mcastd/$folder/S*; do
			[ ! -f $script ] && continue
			if [ $verbose -eq 1 ]; then
				echo "** $script $target"
			fi
			sh $script $target
		done
	fi
}

dump_proc_files() {
	for file in \
		/proc/net/ip_mr_vif \
		/proc/net/ip_mr_cache \
		/proc/net/ip6_mr_vif \
		/proc/net/ip6_mr_cache; do
		if [ -e ${file} ]; then
			show_cmd cat ${file}
		fi
	done
}

case $1 in
	start|boot)
		modprobe mcastd-core
		modprobe mcastd-proxy
		run_scripts init.d start 0

		tr181-mcastd -D
		;;
	stop|shutdown)
		if [ -f /var/run/${name}.pid ]; then
			kill `cat /var/run/${name}.pid`
		else
			killall ${name}
		fi
		# give the plugin time to shutdown properly.
		sleep 1

		run_scripts init.d stop 0
		rmmod mcastd-proxy
		# Sometimes tr181-mcastd is not completely stopped and still depends
		# on mcastd-core. Then modprobe command below to remove mcastd-core
		# fails. Wait 1 second if refcnt for mcastd_core is not 0.
		# NOTE: Linux replaces dashes by underscores in /proc/modules.
		core_info=$(grep mcastd_core /proc/modules)
		if [ -n "$core_info" ]; then
			ref_cnt=$(echo $core_info | cut -d" " -f3)
			if [ $ref_cnt -ne 0 ]; then
				sleep 1
			fi
		fi
		rmmod mcastd-core
		;;
	debuginfo|d)
		process_debug_info ${datamodel_root}
		# If GET_DEBUG is 1, this script is called from getDebugInformation. Then
		# do not dump stuff which is already dumped by that script.
		if [ "$GET_DEBUG" != "1" ]; then
			show_cmd grep mcastd /version.txt
			echo "=============================================="
			# If mcastd processes an IGMP/MLD report, it queries the FDB
			# (Forwarding Database) of the bridge on which it is snooping to get
			# the port of the bridge on which the report arrived. Dump the
			# content of that database.
			show_cmd ip -B n
		fi
		snooping_enabled_lines=$(ba-cli "ubus-protected; pcb-protected; MCASTD.Intf.*.SnoopingEnable?"|grep SnoopingEnable=1)
		for line in $snooping_enabled_lines; do
			intf=$(echo "$line" | sed 's/.SnoopingEnable=1//')
			echo "=============================================="
			echo "[$(date)]: ba-cli ${intf}.getGroups()"
			ba-cli "${intf}.getGroups()"
		done
		# Show MC addresses for all IFs
		show_cmd ip maddr show
		dump_proc_files
		run_scripts debuginfo debuginfo 1
		;;

	restart)
		$0 stop
		$0 start
		;;
	log)
		echo "TODO"
		;;
	*)
		echo "Usage: $0 [start|stop|debuginfo|restart|log]"
		;;
esac
