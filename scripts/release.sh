#!/usr/bin/env bash
set -euo pipefail

DRY_RUN=false
TARGET_ARG="patch"

usage() {
  echo "Usage: $0 [--dry-run] [patch|minor|major|X.Y.Z|vX.Y.Z]"
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --dry-run)
      DRY_RUN=true
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      TARGET_ARG="$1"
      shift
      ;;
  esac
done

CURRENT_BRANCH=$(git branch --show-current)
if [[ "${CURRENT_BRANCH}" != "main" ]]; then
  echo "Error: releases must be run from 'main' (currently on '${CURRENT_BRANCH}')." >&2
  exit 1
fi

if [[ -n "$(git status --porcelain)" ]]; then
  echo "Error: working tree is not clean. Commit or stash changes first." >&2
  exit 1
fi

if [[ "${DRY_RUN}" == "false" ]]; then
  echo "Fetching latest tags and commits from origin..."
  git fetch --tags origin
  git pull --rebase origin main
fi

LATEST_TAG=$(git tag --sort=-v:refname | grep -E '^v[0-9]+\.[0-9]+\.[0-9]+$' | head -n 1 || true)

bump_semver() {
  local base="$1"
  local kind="$2"
  IFS='.' read -r major minor patch <<< "${base}"
  case "${kind}" in
    patch)
      echo "${major}.${minor}.$((patch + 1))"
      ;;
    minor)
      echo "${major}.$((minor + 1)).0"
      ;;
    major)
      echo "$((major + 1)).0.0"
      ;;
    *)
      echo "Error: invalid bump argument '${kind}'." >&2
      usage >&2
      exit 1
      ;;
  esac
}

if [[ "${TARGET_ARG}" =~ ^v?([0-9]+\.[0-9]+\.[0-9]+)$ ]]; then
  NEW_VER="${BASH_REMATCH[1]}"
elif [[ -z "${LATEST_TAG}" ]]; then
  RAW_FILE_VER="0.1.0"
  if [[ -f version.txt ]]; then
    RAW_FILE_VER="$(tr -d '[:space:]' < version.txt)"
    RAW_FILE_VER="${RAW_FILE_VER#v}"
  fi
  if [[ ! "${RAW_FILE_VER}" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    echo "Error: version.txt ('${RAW_FILE_VER}') is not valid semver." >&2
    exit 1
  fi
  if [[ "${TARGET_ARG}" == "patch" ]]; then
    NEW_VER="${RAW_FILE_VER}"
  else
    NEW_VER="$(bump_semver "${RAW_FILE_VER}" "${TARGET_ARG}")"
  fi
else
  CURRENT_VER="${LATEST_TAG#v}"
  NEW_VER="$(bump_semver "${CURRENT_VER}" "${TARGET_ARG}")"
fi

NEW_TAG="v${NEW_VER}"

if git rev-parse -q --verify "refs/tags/${NEW_TAG}" >/dev/null 2>&1; then
  echo "Error: tag '${NEW_TAG}' already exists." >&2
  exit 1
fi

echo "Current version: ${LATEST_TAG:-<none>}"
echo "Target version:  ${NEW_TAG} (version.txt: ${NEW_VER})"

if [[ "${DRY_RUN}" == "true" ]]; then
  echo "Dry run complete; no checks, commits, tags, or pushes performed."
  exit 0
fi

echo "Running pre-release validation (task check, task test, task merge)..."
task check
task test
task merge

CURRENT_FILE_VER=""
if [[ -f version.txt ]]; then
  CURRENT_FILE_VER="$(tr -d '[:space:]' < version.txt)"
fi
if [[ "${CURRENT_FILE_VER}" != "${NEW_VER}" ]]; then
  echo "Bumping version.txt to ${NEW_VER}..."
  printf '%s\n' "${NEW_VER}" > version.txt
  git add version.txt
  git commit -m "chore(release): bump version to ${NEW_TAG}"
fi

if [[ -n "$(git status --porcelain)" ]]; then
  echo "Error: working directory not clean before tagging." >&2
  exit 1
fi

echo "Tagging release ${NEW_TAG}..."
git tag -a "${NEW_TAG}" -m "Release ${NEW_TAG}"

echo "Pushing atomically..."
git push --atomic origin main "${NEW_TAG}"

echo "Release ${NEW_TAG} pushed successfully!"
