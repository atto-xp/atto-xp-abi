; Abstract all-or-nothing wire-batch admissibility obligations, bounded to
; 8-bit operation counts. Concrete native source is verified separately by the
; C refinement/mutation test. Not AttoLang compiler or ABI guest execution.
(set-logic QF_BV)
(declare-fun reported () (_ BitVec 8))
(declare-fun seen () (_ BitVec 8))
(declare-fun rootValid () Bool)
(declare-fun parentsValid () Bool)
(declare-fun bytesWellFormed () Bool)
(define-fun admitted () Bool
  (and (bvugt reported #x00) (bvule reported #x80)
       (= seen reported) rootValid parentsValid bytesWellFormed))

; A count mismatch cannot be admitted.
(push 1)
(assert admitted)
(assert (distinct seen reported))
(check-sat)
(pop 1)
; Root-free scene cannot be committed.
(push 1)
(assert admitted)
(assert (not rootValid))
(check-sat)
(pop 1)
; No admitted batch with an orphan/dangling parent.
(push 1)
(assert admitted)
(assert (not parentsValid))
(check-sat)
(pop 1)
; Zero-operation batches cannot be promoted.
(push 1)
(assert admitted)
(assert (= reported #x00))
(check-sat)
(pop 1)

; Negative control: an incorrectly weakened root/count/parent check accepts
; a malformed batch; this MUST be satisfiable as a counterexample.
(define-fun weakAdmit () Bool
  (and (bvugt reported #x00) (bvule reported #x80) bytesWellFormed))
(push 1)
(assert (= reported #x02))
(assert (= seen #x01))
(assert (not rootValid))
(assert (not parentsValid))
(assert bytesWellFormed)
(assert weakAdmit)
(check-sat)
(pop 1)
; Positive nonvacuous reference admissibility witness.
(push 1)
(assert (= reported #x02))
(assert (= seen #x02))
(assert rootValid)
(assert parentsValid)
(assert bytesWellFormed)
(assert admitted)
(check-sat)
(pop 1)
