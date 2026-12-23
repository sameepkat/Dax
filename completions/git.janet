# Lazy-loaded context-aware completions for git

(def- git-subcommands
  ["add" "am" "bisect" "branch" "checkout" "cherry-pick" "clean"
   "clone" "commit" "diff" "fetch" "grep" "init" "log" "merge"
   "mv" "pull" "push" "rebase" "reset" "restore" "revert" "rm"
   "show" "stash" "status" "switch" "tag" "worktree"])

(def- git-global-flags
  ["-C" "-c" "--version" "--help" "--no-pager" "--bare"])

(def- git-sub-flags
  {"commit" ["-a" "--all" "-m" "--message" "--amend" "--no-edit" "-s" "--signoff" "-v" "--verbose"]
   "add" ["-A" "--all" "-p" "--patch" "-u" "--update" "-f" "--force" "-n" "--dry-run"]
   "log" ["--oneline" "--graph" "--decorate" "--all" "--stat" "-p" "--patch" "-n"]
   "diff" ["--staged" "--cached" "--stat" "--name-only" "--name-status" "--word-diff"]
   "push" ["-u" "--set-upstream" "-f" "--force" "--force-with-lease" "--tags" "--rebase" "--no-rebase"]
   "pull" ["-u" "--set-upstream" "-f" "--force" "--tags" "--rebase" "--no-rebase"]
   "branch" ["-a" "--all" "-r" "--remotes" "-d" "-D" "-m" "-M" "--show-current" "-v"]
   "checkout" ["-b" "-B" "--detach" "--track" "-f" "--force"]
   "switch" ["-c" "-C" "--detach" "--track" "-f" "--force"]
   "reset" ["--soft" "--mixed" "--hard" "--merge" "--keep"]
   "status" ["-s" "--short" "-b" "--branch" "--porcelain" "-u"]})

(def- git-ref-subcommands
  {"checkout" true "switch" true "merge" true "rebase" true
   "branch" true "cherry-pick" true "show" true "tag" true})

(defn- find-sub [words cword]
  (var found nil)
  (for i 1 (min cword (length words))
    (def w (get words i))
    (when (and (nil? found) (> (length w) 0) (not (string/has-prefix? "-" w)))
      (set found w)))
  found)

(defn- filter-prefix [items prefix]
  (filter (fn [item] (string/has-prefix? prefix item)) items))

(defn- git-refs [prefix]
  (def res (dax/execute ["git" "for-each-ref" "--format=%(refname:short)" "refs/heads" "refs/tags"]))
  (if (= (res :exit-code) 0)
    (let [lines (string/split "\n" (string/trim (res :stdout)))]
      (filter-prefix (filter (fn [s] (> (length s) 0)) lines) prefix))
    []))

(dax/register-completion "git"
  (fn [words cword prefix]
    (def sub (find-sub words cword))
    (cond
      (nil? sub)
      (if (string/has-prefix? "-" prefix)
        (filter-prefix git-global-flags prefix)
        (filter-prefix git-subcommands prefix))

      (string/has-prefix? "-" prefix)
      (filter-prefix (get git-sub-flags sub ["-h" "--help" "-q" "--quiet" "-v" "--verbose"]) prefix)

      (= sub "stash")
      (filter-prefix ["push" "pop" "apply" "list" "show" "drop" "clear" "branch"] prefix)

      (get git-ref-subcommands sub false)
      (let [refs (git-refs prefix)]
        (if (> (length refs) 0) refs nil))

      nil)))
