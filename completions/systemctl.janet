# Lazy-loaded context-aware completions for systemctl

(def- systemctl-subcommands
  ["status" "start" "stop" "restart" "reload" "enable" "disable"
   "mask" "unmask" "is-active" "is-enabled" "list-units"
   "list-unit-files" "daemon-reload" "cat" "edit" "show"])

(def- systemctl-flags
  ["--user" "--system" "--type" "--state" "--no-pager" "--now" "--full" "-l" "--lines" "--help"])

(defn- find-sub [words cword]
  (var found nil)
  (for i 1 (min cword (length words))
    (def w (get words i))
    (when (and (nil? found) (> (length w) 0) (not (string/has-prefix? "-" w)))
      (set found w)))
  found)

(defn- filter-prefix [items prefix]
  (filter (fn [item] (string/has-prefix? prefix item)) items))

(dax/register-completion "systemctl"
  (fn [words cword prefix]
    (def sub (find-sub words cword))
    (cond
      (string/has-prefix? "-" prefix) (filter-prefix systemctl-flags prefix)
      (nil? sub) (filter-prefix systemctl-subcommands prefix)
      nil)))
