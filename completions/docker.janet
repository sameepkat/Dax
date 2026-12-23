# Lazy-loaded context-aware completions for docker

(def- docker-subcommands
  ["build" "compose" "container" "cp" "exec" "image" "images"
   "info" "inspect" "kill" "login" "logout" "logs" "network"
   "ps" "pull" "push" "restart" "rm" "rmi" "run" "start"
   "stats" "stop" "system" "tag" "version" "volume"])

(def- docker-flags
  ["-d" "-it" "--rm" "--name" "-p" "-v" "-e" "--env" "--network" "-f" "--help"])

(defn- find-sub [words cword]
  (var found nil)
  (for i 1 (min cword (length words))
    (def w (get words i))
    (when (and (nil? found) (> (length w) 0) (not (string/has-prefix? "-" w)))
      (set found w)))
  found)

(defn- filter-prefix [items prefix]
  (filter (fn [item] (string/has-prefix? prefix item)) items))

(dax/register-completion "docker"
  (fn [words cword prefix]
    (def sub (find-sub words cword))
    (cond
      (nil? sub) (filter-prefix docker-subcommands prefix)
      (= sub "compose") (filter-prefix ["up" "down" "build" "logs" "ps" "exec" "restart" "pull" "stop" "start"] prefix)
      (= sub "system") (filter-prefix ["df" "events" "info" "prune"] prefix)
      (string/has-prefix? "-" prefix) (filter-prefix docker-flags prefix)
      nil)))
