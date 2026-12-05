# БібМ

Бібліотека Мавки. Це окремий від Мавки проєкт, який надає додаткові можливості для Мавки через РМв1.

## Будування

Треба:

- GNU/Linux
- [Ціль](https://ціль.мавка.укр) _0.87.0_
- Clang
- [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (для компіляції для Windows)
- [osxcross](https://github.com/tpoechtrager/osxcross) (для компіляції для MacOS, треба [MacOSX 14.0 SDK](https://github.com/roblabla/MacOSX-SDKs/releases/tag/macosx14.0))

Перед будуванням треба завантажити необхідні бібліотеки:

```shell
bash scripts/download_libs.sh
```

І далі вже можна будувати:

```shell
bash scripts/build.sh debug linux-x86_64
```

Збудований виконуваний файл буде тут:

```shell
./будування/{ВЕРСІЯ}/лінукс-ікс86_64/відлагодження/готове/бібм
```

Доступні режими будування:

- `debug`
- `release`

Доступні платформи будування:

- `linux-x86_64`
- `linux-aarch64`
- `macos-x86_64`
- `macos-aarch64`
- `windows-x86_64`
- `windows-aarch64`
- `android-aarch64`
- `wasm64`

Для будування для Windows треба вказати **абсолютний** шлях до [llvm-mingw](https://github.com/mstorsjo/llvm-mingw/releases/tag/20260616):

```shell
LLVM_MINGW_PATH="$HOME/Compilers/llvm-mingw-20260616-ucrt-ubuntu-22.04-x86_64" bash scripts/build.sh debug windows-x86_64
```

Для будування для MacOS треба вказати **абсолютний** шлях до збудованого [osxcross](https://github.com/tpoechtrager/osxcross) ([MacOSX 14.0 SDK](https://github.com/roblabla/MacOSX-SDKs/releases/tag/macosx14.0)):

```shell
OSXCROSS_PATH="$HOME/Compilers/osxcross/target" bash scripts/build.sh debug macos-x86_64
```

Для будування для Android треба вказати **абсолютний** шлях до [NDK](https://developer.android.com/ndk/downloads):

```shell
ANDROID_NDK_HOME="$HOME/Compilers/android-ndk-r27d" bash scripts/build.sh debug android-aarch64
```

### Як збудувати osxcross

```shell
mkdir -p $HOME/Compilers
cd $HOME/Compilers

git clone https://github.com/tpoechtrager/osxcross.git --depth=1

cd osxcross

wget -P tarballs https://github.com/roblabla/MacOSX-SDKs/releases/download/macosx14.0/MacOSX14.0.sdk.tar.xz

UNATTENDED=1 ./build.sh
```

## Розробка

БібМ написано мовою Ціль. Але.
Деякі частини, такі як взаємодія з операційною системою (Unix/Windows), написані мовою _C (eng)_ (зараз зробити інакше не вийде).
Тому під час розробки це треба мати наувазі - використання _C (eng)_ лише для крайньої необхідності.

Усі файли, що написані мовою _C (eng)_, розташовуються в папці `external`.

В папці `external/cstd` знаходяться необхідні файли для компілювання для Linux/MacOS/Android використовуючи C(eng) stdlib.

В папці `external/windows` знаходяться необхідні файли для компілювання для Windows.

В папці `scripts` знаходяться скрипти для будування БібМ та інші скрипти.
