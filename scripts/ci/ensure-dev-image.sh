#!/usr/bin/env bash
#
# scripts/ci/ensure-dev-image.sh
#
# Ensures that locally-tagged `cpp-dev:$V_TAG` and `dvmdostem-dev:$V_TAG`
# images exist (the tags docker-compose.yml expects), reusing a cached image
# archive from GitHub Actions or a dependency-tagged image from GHCR. Both
# caches are keyed on the content of the files that actually affect the image
# (Dockerfile, requirements). $V_TAG itself (git describe output) changes on
# nearly every commit, so it is unsuitable as a cache key -- that's what this
# script works around.
#
# GitHub Actions supplies DEV_IMAGE_TAR and owns the persistent Actions-cache
# restore/save lifecycle. This script does not create a cache entry itself:
# it loads a restored archive when present, and writes a new archive on a miss
# so the actions/cache post-step can save it after a successful job. Therefore,
# a successful build can serve later jobs in the same workflow and eligible
# later workflow runs even if publishing the GHCR image fails.
#
# The image lookup order is:
#   1. restored DEV_IMAGE_TAR archive
#   2. dependency-tagged image in GHCR
#   3. local Docker build
#
# A missing GHCR manifest is an expected cache miss, not by itself a failure.
# The script then builds the image and creates the local V_TAG alias expected
# by docker-compose.
#
# Usage:
#   scripts/ci/ensure-dev-image.sh [target]
#   default target: dev
#
# Environment variables:
#   V_TAG             - tag docker-compose.yml expects locally (defaults to git describe)
#   GITHUB_REPOSITORY - "owner/repo", set automatically in GitHub Actions
#   GITHUB_ACTOR      - set automatically in GitHub Actions
#   GITHUB_TOKEN      - needs packages:write to push, packages:read to pull
#   DEV_IMAGE_TAR     - optional path to a `docker save` tarball of the dev image,
#                       used as a fallback cache (e.g. via actions/cache) when the
#                       GHCR image is unavailable or cannot be pushed

set -euo pipefail

TARGET="${1:-dev}"
GITHUB_REPOSITORY="${GITHUB_REPOSITORY:-uaf-arctic-eco-modeling/dvm-dos-tem}"
GITHUB_ACTOR="${GITHUB_ACTOR:-${USER:-runner}}"
V_TAG="${V_TAG:-$(git describe --tags 2>/dev/null || echo latest)}"

REGISTRY="ghcr.io/${GITHUB_REPOSITORY,,}"
HOSTUID="$(id -u)"
HOSTGID="$(id -g)"

# The image bakes in the container user's UID/GID, which must match the host
# user for the bind-mounted /work to be writable, so they are part of the key.
DEPS_TAG="deps-$( (cat Dockerfile requirements_general_dev.txt requirements_mapping.txt; echo "${HOSTUID}:${HOSTGID}") | sha256sum | cut -c1-16)"

echo "Target image: ${TARGET}"
echo "Dependency (cache) tag: ${DEPS_TAG}"
echo "Local alias tag (V_TAG): ${V_TAG}"

if [[ -n "${GITHUB_OUTPUT:-}" ]]; then
  echo "deps_tag=${DEPS_TAG}" >> "$GITHUB_OUTPUT"
fi

if [[ -n "${GITHUB_TOKEN:-}" ]]; then
  # Login is needed both to pull an existing private package and to publish a
  # newly-built image. The workflow may still continue if a later push fails.
  echo "${GITHUB_TOKEN}" | docker login ghcr.io -u "${GITHUB_ACTOR}" --password-stdin
fi

case "${TARGET}" in
  dev)
    # Prefer the workflow-level tarball cache. It avoids a network pull and
    # still works when the workflow token cannot read or write GHCR.
    if [[ -n "${DEV_IMAGE_TAR:-}" && -s "${DEV_IMAGE_TAR}" ]] \
        && gzip -dc "${DEV_IMAGE_TAR}" | docker load \
        && docker image inspect "dvmdostem-dev:${DEPS_TAG}" >/dev/null 2>&1; then
      echo "Cache hit -- loaded dev image from ${DEV_IMAGE_TAR}."
      docker tag "dvmdostem-dev:${DEPS_TAG}" "dvmdostem-dev:${V_TAG}"
    # GHCR is the shared cache for other runners and workflow runs. The
    # dependency tag is stable until image inputs or the runner UID/GID change.
    elif docker pull "${REGISTRY}/dvmdostem-dev:${DEPS_TAG}"; then
      echo "Cache hit -- reusing published dev image, skipping build."
      docker tag "${REGISTRY}/dvmdostem-dev:${DEPS_TAG}" "dvmdostem-dev:${DEPS_TAG}"
      docker tag "dvmdostem-dev:${DEPS_TAG}" "dvmdostem-dev:${V_TAG}"
    else
      # Neither cache contained the dependency-tagged image, so build the
      # stages locally and publish them opportunistically when credentials are
      # available.
      echo "Cache miss -- building cpp-dev and dvmdostem-dev images."

      # The Dockerfile's dvmdostem-dev stage does `FROM cpp-dev:$GIT_VERSION`, a
      # cross-image reference rather than an internal multi-stage build name, so
      # cpp-dev must be built and tagged first under the same tag value.
      docker build --build-arg GIT_VERSION="${DEPS_TAG}" \
                   --build-arg UID="${HOSTUID}" --build-arg GID="${HOSTGID}" \
                   --target cpp-dev --tag "cpp-dev:${DEPS_TAG}" .
      docker build --progress plain \
                   --build-arg GIT_VERSION="${DEPS_TAG}" \
                   --build-arg UID="${HOSTUID}" --build-arg GID="${HOSTGID}" \
                   --target dvmdostem-dev --tag "dvmdostem-dev:${DEPS_TAG}" .

      if [[ -n "${GITHUB_TOKEN:-}" ]]; then
        docker tag "cpp-dev:${DEPS_TAG}" "${REGISTRY}/cpp-dev:${DEPS_TAG}"
        docker tag "dvmdostem-dev:${DEPS_TAG}" "${REGISTRY}/dvmdostem-dev:${DEPS_TAG}"
        docker push "${REGISTRY}/cpp-dev:${DEPS_TAG}" || echo "::warning::GHCR push of cpp-dev failed (package write access?)"
        docker push "${REGISTRY}/dvmdostem-dev:${DEPS_TAG}" || echo "::warning::GHCR push of dvmdostem-dev failed (package write access?)"
      fi

      docker tag "dvmdostem-dev:${DEPS_TAG}" "dvmdostem-dev:${V_TAG}"
    fi

    # Only the final image is needed in the workflow cache; its layers include
    # cpp-dev's. Do not overwrite a restored archive: actions/cache must see a
    # missing path to save a new entry after a cache miss.
    if [[ -n "${DEV_IMAGE_TAR:-}" && ! -s "${DEV_IMAGE_TAR}" ]]; then
      mkdir -p "$(dirname "${DEV_IMAGE_TAR}")"
      docker save "dvmdostem-dev:${DEPS_TAG}" | gzip -1 > "${DEV_IMAGE_TAR}" || rm -f "${DEV_IMAGE_TAR}"
    fi
    ;;
  *)
    echo "Unknown target: ${TARGET}" >&2
    exit 1
    ;;
esac
