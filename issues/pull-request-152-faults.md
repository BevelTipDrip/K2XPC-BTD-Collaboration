---
id: pull-request-152-faults
kind: issue
title: "Two faults of ours that we know of are still in the open pull request 152"
state: done
priority: medium
opened: 2027-01-02
updated: 2027-01-02
cards:
  - "[[particles-before]]"
  - "[[views-shared]]"
issues:
  - "[[upstream-contributions]]"
docs:
  - data/particle-crash-2026-12-31.txt
---
## Now (2027-01-02)

**Done 2027-01-02:** the pull request is closed, and the closing comment names both faults (the user's go). What stood here before:

Both are mended in our own line and not in the branch of the pull request, `pr/less-waiting` (ff4cdb5; compared on 2027-01-02). Pull requests 153 and 154 lie on top of that branch and have them too.
**Whether anything is said or changed there is the user's decision.** They decided on 2026-12-29 that no more effort goes into the open pull requests ([[upstream-contributions]]). Nothing in these notes says that the author knows of them.

## Known

- **A crash in [[particles-before]]** (mended in e76a28c, 2026-12-31): a request about something that had gone with its particle system. The user met it in the cut scene after the tank battle. The switch is on by itself in the pull request.
- **A rounding in [[views-shared]]** (mended in bbc0da1, 2026-12-29): the helpers round to the nearest where the SPU cuts off; one thing at the edge of the view decided otherwise in some 600 pictures.
- Our release 0.1.0 has the crash, 0.1.1 and later have not.

## To do, when it is its turn

1. The user decides: leave it, say it, or push the two corrections. Each of these needs its own go.

## Ruled out

## Evidence

[particle-crash-2026-12-31.txt](../docs/data/particle-crash-2026-12-31.txt).

## Timeline

- 2027-01-02: opened in a review of all notes.
