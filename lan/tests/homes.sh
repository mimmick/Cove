# two homes, each behind a router of its own. $1, $2: open or strict (another port for everyone it talks to)
for i in 1 2; do ip netns del home$i; ip netns del rt$i; ip link del out$i; done 2>/dev/null
echo 1 > /proc/sys/net/ipv4/ip_forward
for i in 1 2; do
  ip netns add home$i; ip netns add rt$i
  ip link add out$i type veth peer name wan netns rt$i; ip addr add 198.18.$i.1/24 dev out$i; ip link set out$i up
  ip -n rt$i addr add 198.18.$i.2/24 dev wan; ip -n rt$i link set wan up; ip -n rt$i route add default via 198.18.$i.1
  ip link add lan0 netns rt$i type veth peer name eth0 netns home$i; ip -n rt$i addr add 192.168.$i.1/24 dev lan0; ip -n rt$i link set lan0 up
  ip -n home$i addr add 192.168.$i.10/24 dev eth0; ip -n home$i link set eth0 up; ip -n home$i link set lo up; ip -n home$i route add default via 192.168.$i.1
  ip netns exec rt$i sh -c 'echo 1 > /proc/sys/net/ipv4/ip_forward'
  m=$1; [ $i = 2 ] && m=$2
  r=; [ $m = strict ] && r=--random-fully
  ip netns exec rt$i iptables -t nat -A POSTROUTING -o wan -p udp -j MASQUERADE $r
  ip netns exec rt$i iptables -t nat -A POSTROUTING -o wan -j MASQUERADE
  ip netns exec rt$i iptables -A FORWARD -i wan -m conntrack --ctstate ESTABLISHED,RELATED -j ACCEPT
  ip netns exec rt$i iptables -A FORWARD -i wan -j DROP
  ip netns exec rt$i iptables -A INPUT -i wan -m conntrack --ctstate ESTABLISHED,RELATED -j ACCEPT; ip netns exec rt$i iptables -A INPUT -i wan -j DROP
done
