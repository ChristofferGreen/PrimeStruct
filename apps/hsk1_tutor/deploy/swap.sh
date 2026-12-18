#!/bin/sh
# Swap the running StepByStep container for a new one made from local/stepbystep:latest, without the 40 s gap of
# `docker rm -f` followed by `docker run` (TODO-6835). Run on the server after `docker build`.
#
# The new container starts under a second name and reads and validates the course while the old one keeps serving. Only
# when its log says "listening on" is the old one removed and the new one renamed, so the proxy's name `StepByStep`
# is unanswered for about a second. A learner's state is read from /data when their session first reaches a container
# and written after every change, so the new container holds no learner state before the swap and the volume has one
# writer at a time. If the new container does not start (a course problem), the old one is left running.
set -u
NAME=StepByStep
NEXT=StepByStep-next
IMAGE=local/stepbystep:latest
WAIT_SECONDS=${WAIT_SECONDS:-300}

docker rm -f "$NEXT" >/dev/null 2>&1
docker run -d --name "$NEXT" --restart no --network "$NAME" -v "$HOME/hsk1-tutor/data:/data" -e SECURE_COOKIES=1 \
  --label cosmos-network-name="$NAME" --label cosmos-force-network-secured=true "$IMAGE" >/dev/null || exit 1

waited=0
until docker logs "$NEXT" 2>&1 | grep -q "listening on"; do
  if [ "$(docker inspect -f '{{.State.Running}}' "$NEXT" 2>/dev/null)" != "true" ] || [ "$waited" -ge "$WAIT_SECONDS" ]; then
    echo "new container did not start; the old one keeps running. Its log:"
    docker logs --tail 20 "$NEXT" 2>&1
    docker rm -f "$NEXT" >/dev/null 2>&1
    exit 1
  fi
  sleep 2
  waited=$((waited + 2))
done

docker rm -f "$NAME" >/dev/null 2>&1
docker rename "$NEXT" "$NAME" || exit 1
docker update --restart unless-stopped "$NAME" >/dev/null || exit 1
docker logs --tail 2 "$NAME" 2>&1
echo "swapped after ${waited}s"
