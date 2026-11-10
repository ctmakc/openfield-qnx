#!/bin/bash
# Build and boot a QNX 8.0 x86_64 QEMU image that carries ofnode, selftest and device.key in /data.
# Works without root, without a bridge and without KVM (user-mode networking, TCG).
#
#   source ~/qnx800/qnxsdp-env.sh && make qnx
#   qnx/vm/make-vm.sh build   # writes local/snippets, runs mkqnximage in $VM_DIR
#   qnx/vm/make-vm.sh boot    # starts QEMU in the background, serial log in $VM_DIR/console.log
#   qnx/vm/make-vm.sh ssh 'uname -a'
#   qnx/vm/make-vm.sh stop
#
# Ports on the host: 127.0.0.1:2222 -> guest 22 (ssh), 127.0.0.1:14550/udp -> guest 14550 (MAVLink).
set -euo pipefail
REPO=$(cd "$(dirname "$0")/../.." && pwd)
VM_DIR=${VM_DIR:-$HOME/qnx-vm}
SSH_KEY=${SSH_KEY:-$HOME/.ssh/qnx_vm_ed25519}
QEMU=${QEMU:-qemu-system-x86_64}
CPU=${CPU:-max}

ssh_cmd() {
  ssh -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR \
      -i "$SSH_KEY" -p 2222 root@127.0.0.1 "$@"
}

case "${1:-}" in
build)
  : "${QNX_TARGET:?source ~/qnx800/qnxsdp-env.sh first}"
  [ -f "$REPO/build/x86_64/ofnode" ] || { echo "run 'make qnx' first" >&2; exit 1; }
  [ -f "$REPO/device.key" ] || head -c 32 /dev/urandom > "$REPO/device.key"
  [ -f "$SSH_KEY" ] || ssh-keygen -q -t ed25519 -N '' -f "$SSH_KEY"
  mkdir -p "$VM_DIR"
  cd "$VM_DIR"
  # First run creates local/ with placeholder snippets.
  [ -d local/snippets ] || mkqnximage --type=qemu --arch=x86_64 --noprompt \
      --ssh-ident="$SSH_KEY.pub" --ip=dhcp --ram=1G --hostname=ofnode-qnx
  S=local/snippets
  # SDP 8.0 patchsets ship OpenSSH 10.4, which needs sshd-auth; the stock mkqnximage template only
  # adds sshd-session, so the stock sshd exits. Add sshd-auth and a config that names it.
  cat > $S/system_files.custom <<'EOF'
bin/sshd-auth=usr/libexec/sshd-auth
[perms=444] etc/ssh/sshd_config.ofnode={
Protocol 2
HostKey /data/var/ssh/ssh_host_rsa_key
HostKey /data/var/ssh/ssh_host_ed25519_key
AuthorizedKeysFile	.ssh/authorized_keys
UsePAM yes
PasswordAuthentication no
PermitUserEnvironment yes
PidFile none
Subsystem sftp /system/bin/sftp-server
SshdSessionPath /system/bin/sshd-session
SshdAuthPath /system/bin/sshd-auth
}
EOF
  cat > $S/data_files.custom <<EOF
[uid=0 gid=0 perms=755] ofnode=$REPO/build/x86_64/ofnode
[uid=0 gid=0 perms=755] selftest=$REPO/build/x86_64/selftest
[uid=0 gid=0 perms=600] device.key=$REPO/device.key
EOF
  # Under QEMU TCG with -cpu max, OpenSSL's CPU feature probe makes sshd fault; mask the
  # extended feature word for sshd only.
  cat > $S/post_start.custom <<'EOF'
echo "---> Starting sshd (ofnode config)"
OPENSSL_ia32cap='~0x200000000000000:0' /system/bin/sshd -f /system/etc/ssh/sshd_config.ofnode
EOF
  mkqnximage --noprompt --build
  ;;
boot)
  cd "$VM_DIR"
  rm -f output/qemu.pid console.log serial.sock
  kvm=(); [ -w /dev/kvm ] && kvm=(-enable-kvm) && CPU=host
  setsid nohup "$QEMU" -pidfile output/qemu.pid -display none "${kvm[@]}" \
    -chardev socket,id=ser0,path="$VM_DIR/serial.sock",server=on,wait=off,logfile="$VM_DIR/console.log" \
    -serial chardev:ser0 -monitor none -m 1G -smp 2 -cpu "$CPU" \
    -drive file=output/disk-qemu.vmdk,if=ide,id=drv0 \
    -netdev user,id=net0,hostfwd=tcp:127.0.0.1:2222-:22,hostfwd=udp:127.0.0.1:14550-:14550 \
    -device virtio-net-pci,netdev=net0 \
    -object rng-random,filename=/dev/urandom,id=rng0 -device virtio-rng-pci,rng=rng0 \
    -kernel output/ifs.bin > qemu.out 2>&1 < /dev/null &
  for _ in $(seq 1 60); do grep -q "Startup complete" console.log 2>/dev/null && break; sleep 3; done
  sleep 3
  ssh_cmd uname -a
  ;;
ssh) shift; ssh_cmd "$@" ;;
stop) cd "$VM_DIR"; [ -f output/qemu.pid ] && kill "$(cat output/qemu.pid)" && rm -f output/qemu.pid ;;
*) sed -n 2,11p "$0"; exit 1 ;;
esac
