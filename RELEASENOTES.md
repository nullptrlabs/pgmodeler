v2.0.1
------
*Release date: November 27, 2026*
*Changes since:* ***v2.0.0***

This patch release for pgModeler 2.0.x brings the following improvements and fixes:

* [New] Added initial support for PostgreSQL 19, including the new `oid8` and `regdatabase` types.
* [New] Added the PDF format to the graphics file export, producing a vector file of the whole model or one page per paper sheet.
* [New] Added bookmarks to the PDF export, listing the tables and views under their schemas.
* [New] Added the `--export-to-pdf` option to `pgmodeler-cli`.
* [New] Added the selection of a range of pages to the model printing.
* [New] Added a progress window to the model printing, which can be cancelled.
* [Change] PostgreSQL 19 is now the default version.
* [Change] Updated the translations of all languages with the new texts of this release.
* [Change] Much faster loading of large models with many relationships, especially with orthogonal lines.
* [Change] The canvas of large models responds much faster to mouse movements and clicks.
* [Change] Objects are now moved only after the mouse is dragged a small distance, avoiding accidental movements.
* [Change] The crash reports now include a longer stack trace.
* [Fix] Fixed pages being skipped when printing or exporting some models, e.g. with objects at negative coordinates or with scaled pages.
* [Fix] Fixed a false warning about changed paper or margin settings when printing.
* [Fix] Fixed a bug that was removing the points of all relationships when the points of several selected relationships were removed.
* [Fix] Fixed the undo of the segments of orthogonal relationship lines moved by the user.
* [Fix] Fixed some foreign key relationship lines disappearing after editing, removing or undoing changes in relationships.
* [Fix] Fixed the color of foreign key relationship lines being lost when undoing a change in them.
* [Fix] Fixed a memory leak when undoing and redoing changes in relationships.
* [Fix] Fixed a crash when applying a new relationship, table or view after choosing not to discard its changes.
* [Fix] Fixed editing forms closed with the Esc key or the window close button not cancelling the changes.
* [Fix] Fixed some relationship lines still being drawn as orthogonal after changing the line style to curved.
* [Fix] Fixed the model overview not being correctly updated when switching between the scenes of a segmented model.
* [Fix] Fixed a possible crash on startup, reported on macOS.
* [Fix] Fixed the import of functions that return rows of views such as `pg_stat_activity` and `pg_stat_statements`.
