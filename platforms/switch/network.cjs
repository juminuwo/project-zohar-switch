const {isIPv4} = require('node:net');
const fs = require('node:fs');
function addresses() {
    const target = process.env.SWITCH_IP, host = process.env.HOST_IP;
    if (!isIPv4(target) || !isIPv4(host) || target === host)
        throw new Error('Set distinct SWITCH_IP and HOST_IP IPv4 addresses before building or deploying diagnostics.');
    return {target, host};
}
if (require.main === module) {
    const {target, host} = addresses();
    fs.writeFileSync(process.argv[2],
        '#define SWITCH_IP "' + target + '"\n#define HOST_IP "' + host + '"\n', {mode: 0o600});
}
module.exports = addresses;
