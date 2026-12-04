#!/usr/bin/env sh

for pkg in xdocs sass; do
  if ! npm list -g --depth=0 "$pkg" >/dev/null 2>&1; then
    echo "Installing $pkg globally..."
    npm install -g "$pkg"
  else
    echo "$pkg is already installed globally."
  fi
done

BIBM_VERSION="$(cat "../ВЕРСІЯ")"

rm -rf ".будування/документація"
rm -rf ".будування/версії/$BIBM_VERSION"

докс перетворити --вхід=документація --вихід=".будування/версії/$BIBM_VERSION/документація" --вигляд=тема
докс перетворити --вхід=документація --вихід=".будування/документація" --вигляд=тема
cp -a ресурси index.html 404.html .xdocssitemapignore robots.txt CNAME .будування
докс карта --вхід=.будування --вихід=.будування --домен=біб.мавка.укр
find .будування -type f -name "*.html" -exec sed -i "s/{{МІТКА_ЧАСУ}}/$(date +%s)/g" {} \;
find .будування -type f -name "*.html" -exec sed -i "s/{{ВЕРСІЯ_БІБМ}}/$BIBM_VERSION/g" {} \;

find .будування/версії -type f -name "*.html" -exec sed -i "s/{{ВЕРСІЯ_БІБМ_УМОВНО}}/ $BIBM_VERSION/g" {} \;
find .будування/документація -type f -name "*.html" -exec sed -i "s/{{ВЕРСІЯ_БІБМ_УМОВНО}}//g" {} \;
