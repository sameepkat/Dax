# Lazy-loaded context-aware completions for pacman

(def- pacman-ops
  ["-S" "-Syu" "-Syyu" "-Ss" "-Si" "-Sc" "-Scc"
   "-R" "-Rs" "-Rns" "-Q" "-Qe" "-Qi" "-Ql" "-Qo" "-Qs"
   "-U" "-F" "--noconfirm" "--needed" "--help"])

(dax/register-completion "pacman"
  (fn [words cword prefix]
    (if (or (= cword 1) (string/has-prefix? "-" prefix))
      (filter (fn [item] (string/has-prefix? prefix item)) pacman-ops)
      nil)))
