# What ./package.sh builds the Linux package in: a system with an old glibc (2.35), so that the package also runs on
# systems that are not as new as the one of the developer. SDL3, OpenAL Soft, the declarations of Vulkan, the shader
# compiler and xxd are newer than those of the system.
FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
	ca-certificates curl xz-utils bzip2 make ninja-build pkg-config python3 python3-pip \
	clang-15 g++-12 lld-15 \
	libvulkan-dev libgles-dev libegl-dev libgl-dev libdrm-dev libgbm-dev \
	libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev \
	libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev \
	libasound2-dev libpulse-dev libpipewire-0.3-dev libdbus-1-dev libibus-1.0-dev libudev-dev \
	&& rm -rf /var/lib/apt/lists/* \
	&& ln -s clang-15 /usr/bin/clang && ln -s clang++-15 /usr/bin/clang++ \
	&& pip3 install --no-cache-dir cmake==3.31.6

RUN mkdir /tmp/build && cd /tmp/build \
	&& curl -fsSLO https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz \
	&& curl -fsSLO https://openal-soft.org/openal-releases/openal-soft-1.25.2.tar.bz2 \
	&& curl -fsSL -o glslang-16.6.0.tar.gz https://github.com/KhronosGroup/glslang/archive/refs/tags/16.6.0.tar.gz \
	&& curl -fsSLO https://raw.githubusercontent.com/vim/vim/v9.1.0900/src/xxd/xxd.c \
	&& echo "60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427  SDL3-3.4.22.tar.gz" >> sums \
	&& echo "1dbaac44e7579d5bc8847ca8db4b2e8b9fd3961041f35ee20def4958301e1089  openal-soft-1.25.2.tar.bz2" >> sums \
	&& echo "9c09b901149c729df745057dafa815278aaa101b84d2b6e14f16a42de52f97f2  glslang-16.6.0.tar.gz" >> sums \
	&& echo "4fd4a6545c3c8a9a474c22c1e794987c6f4c66541727ac23463c11d8243ea9ea  xxd.c" >> sums \
	&& sha256sum -c sums \
	&& for name in *.tar.*; do tar xf "$name"; done \
	&& export CC=gcc-12 CXX=g++-12 \
	&& cmake -S SDL3-3.4.22 -B sdl -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local -DCMAKE_INSTALL_LIBDIR=lib \
		-DSDL_STATIC=OFF -DSDL_TEST_LIBRARY=OFF -DSDL_X11_XSCRNSAVER=ON \
	&& cmake --build sdl && cmake --install sdl \
	&& cmake -S openal-soft-1.25.2 -B openal -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local -DCMAKE_INSTALL_LIBDIR=lib \
		-DALSOFT_UTILS=OFF -DALSOFT_EXAMPLES=OFF -DALSOFT_TESTS=OFF \
	&& cmake --build openal && cmake --install openal \
	&& cmake -S glslang-16.6.0 -B glslang -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local -DENABLE_OPT=OFF -DGLSLANG_TESTS=OFF \
	&& cmake --build glslang && cmake --install glslang \
	&& gcc-12 -O2 -DUNIX -o /usr/local/bin/xxd xxd.c \
	&& ldconfig && rm -rf /tmp/build

# Newer declarations of Vulkan; the loader itself is that of the system.
RUN mkdir /tmp/build && cd /tmp/build \
	&& curl -fsSL -o vulkan.tar.gz https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/v1.4.335.tar.gz \
	&& echo "8ee39bee575bdccc1ecacd0bdb26f181841de35d7409a3eca468c6b622daa2f1  vulkan.tar.gz" | sha256sum -c \
	&& tar xf vulkan.tar.gz && cp -r Vulkan-Headers-1.4.335/include/. /usr/local/include/ \
	&& rm -rf /tmp/build
