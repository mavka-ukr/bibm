set -x
set -e

VERSION=$(cat "ВЕРСІЯ")

bash scripts/build.sh debug linux-x86_64

./будування/$VERSION/лінукс-ікс86_64/відлагодження/готове/бібм -мавка ./будування/мавкасо тест.м