#! /usr/bin/env guile
-s
!#
;
; value-readd-test.scm
; Store, delete and then store again a value.
; Minor variant of value-resave-test.scm
;
(use-modules (srfi srfi-1))
(use-modules (opencog) (opencog test-runner))
(use-modules (opencog persist) (opencog persist-rocks))

(include "test-utils.scm")
(whack "/tmp/cog-rocks-value-readd-test")

(opencog-test-runner)

; -------------------------------------------------------------------
; Common setup, used by all tests.

(define (setup-and-store)

	(define storage (RocksStorageNode "rocks:///tmp/cog-rocks-value-readd-test"))
	(cog-open storage)
	(cog-set-value! storage (*-store-frames-*) (cog-atomspace))

	; Splatter some atoms into the various spaces.
	(set-cnt! (Concept "foo") (FloatValue 1 0 3))
	(set-cnt! (Concept "bar") (FloatValue 1 0 4))

	(define base-space (cog-atomspace))
	(define mid1-space (AtomSpace base-space))

	(cog-set-atomspace! mid1-space)
	(set-cnt! (List (Concept "foo") (Concept "bar")) (FloatValue 1 0 5))
	(cog-set-value! storage (*-store-atom-*) (ListLink (Concept "foo") (Concept "bar")))

	(define mid2-space (AtomSpace mid1-space))
	(cog-set-atomspace! mid2-space)

	; Delete it (which writes to DB),
	; but then restore it (which writes again).
	(cog-delete-recursive! (Concept "foo"))
	(cog-extract-recursive! (Concept "foo"))
	(set-cnt! (Concept "foo") (FloatValue 1 0 6))
	(cog-set-value! storage (*-store-atom-*) (ListLink (Concept "foo") (Concept "faa")))

	(define mid3-space (AtomSpace mid2-space))
	(cog-set-atomspace! mid3-space)
	(set-cnt! (List (Concept "foo") (Concept "bar")) (FloatValue 1 0 7))
	(cog-set-value! storage (*-store-atom-*) (ListLink (Concept "foo") (Concept "bar")))

	(define surface-space (AtomSpace mid3-space))
	(cog-set-atomspace! surface-space)
	(cog-set-value! storage (*-store-frames-*) surface-space)

	(cog-set-value! storage (*-close-*))

	; Clear out the spaces, start with a clean slate.
	(cog-atomspace-clear surface-space)
	(cog-atomspace-clear mid3-space)
	(cog-atomspace-clear mid2-space)
	(cog-atomspace-clear mid1-space)
	(cog-atomspace-clear base-space)
)

; -------------------------------------------------------------------
; Test that deep links are found correctly.

(define (test-resave-value)
	(setup-and-store)

	; Start with a blank slate.
	(cog-set-atomspace! (AtomSpace))

	; Load everything.
	(define storage (RocksStorageNode "rocks:///tmp/cog-rocks-value-readd-test"))
	(cog-set-value! storage (*-open-*))
	(define top-space (cog-value-ref (cog-value storage (*-load-frames-*)) 0))
	(cog-set-atomspace! top-space)
	(cog-set-value! storage (*-load-atomspace-*) (cog-atomspace))
	; (cog-rocks-stats storage)
	; (cog-rocks-print storage "")
	(cog-set-value! storage (*-close-*))

	; Grab references into the inheritance hierarchy
	(define surface-space top-space)
	(define mid3-space (cog-outgoing-atom surface-space 0))
	(define mid2-space (cog-outgoing-atom mid3-space 0))
	(define mid1-space (cog-outgoing-atom mid2-space 0))
	(define base-space (cog-outgoing-atom mid1-space 0))

	; Verify the ListLink is as expected.
	(cog-set-atomspace! top-space)
	(define lilly (ListLink (Concept "foo") (Concept "bar")))

	; Verify appropriate atomspace membership
	(test-equal "link-space" mid3-space (cog-atomspace lilly))
	(test-equal "foo-space" base-space (cog-atomspace (gar lilly)))
	(test-equal "bar-space" base-space (cog-atomspace (gdr lilly)))

	; Verify appropriate values
	(test-equal "link-top-tv" 7 (get-cnt lilly))
	(test-equal "foo-top-tv" #f (cog-value (cog-node 'Concept "foo") (Predicate "kayfabe")))
	(test-equal "bar-tv" #f (cog-value (cog-node 'Concept "bar") (Predicate "kayfabe") ))

	; ----------------------------------
	(cog-set-atomspace! mid2-space)
	(test-assert "no-link-2" (not
		(cog-link 'List (Concept "foo") (Concept "bar"))))
	(test-assert "link-2fa" (cog-atom?
		(cog-link 'List (Concept "foo") (Concept "faa"))))
	(test-equal "foo2-space" base-space (cog-atomspace (cog-node 'Concept "foo")))
	(test-equal "bar2-space" base-space (cog-atomspace (cog-node 'Concept "bar")))

	(test-equal "foo2-tv" #f (cog-value (cog-node 'Concept "foo") (Predicate "kayfabe")))
	(test-equal "bar-tv" #f (cog-value (cog-node 'Concept "bar") (Predicate "kayfabe")))

	; ----------------------------------
	(cog-set-atomspace! mid1-space)
	(test-equal "foo1-space" base-space (cog-atomspace (cog-node 'Concept "foo")))
	(test-equal "bar1-space" base-space (cog-atomspace (cog-node 'Concept "bar")))
	(test-equal "link1-space" mid1-space
		(cog-atomspace (cog-link 'List (Concept "foo") (Concept "bar"))))

	(test-equal "foo1-tv" #f (cog-value (cog-node 'Concept "foo") (Predicate "kayfabe")))
	(test-equal "bar-tv" #f (cog-value (cog-node 'Concept "bar") (Predicate "kayfabe")))
	(test-equal "link-1-tv" 5
		(get-cnt (cog-link 'List (Concept "foo") (Concept "bar"))))

)

(define resave-value "test resave2 links")
(test-begin resave-value)
(test-resave-value)
(test-end resave-value)

; ===================================================================
(whack "/tmp/cog-rocks-value-readd-test")
(opencog-test-end)
