# StepByStep (the HSK 1 tutor) as a container. The build context is this directory after `prepare.sh` has filled `src/` and
# `course/` (see README.md): the C++ that `primec --emit=optcpp` makes from main.prime, the stdlib files it links, and the JSON
# course files and word pictures (SVG) the program reads.
FROM gcc:14 AS build
WORKDIR /build
COPY src/app.cpp src/net_shim.cpp src/os_posix.cpp src/net_common.h ./
RUN g++ -std=c++23 -O2 -static -pthread app.cpp net_shim.cpp os_posix.cpp -o hsk1_tutor

FROM alpine:3.22
WORKDIR /data
COPY --from=build /build/hsk1_tutor /usr/local/bin/hsk1_tutor
# The course content: the JSON files read and validated at startup (a bad file stops the container with a message that names
# the file and the entry; strokes.json is read once at startup and served to pages that animate strokes), course/images/*.svg, the word pictures
# the app serves at /images/<file>.svg, and licenses/, the licence texts of the character data.
COPY course/ /course/
# The learners' state files live in DATA_DIR; mount a volume at /data to keep them across restarts.
ENV PORT=8080
ENV DATA_DIR=/data
ENV COURSE_DIR=/course
USER 1000:1000
EXPOSE 8080
CMD ["/usr/local/bin/hsk1_tutor"]
