# Lazy-loaded context-aware completions for dax

(def- dax-subcommands
  ["theme" "addons" "plugins" "market" "browse"
   "install" "remove" "update" "enable" "disable" "tap"])

(def- dax-flags
  ["--help" "--version" "--janet" "--janet-restricted"
   "-c" "-i" "-l" "-s" "-o" "+o"])

(defn- filter-prefix [items prefix]
  (filter (fn [item] (string/has-prefix? prefix item)) items))

(dax/register-completion "dax"
  (fn [words cword prefix]
    (cond
      (= cword 1)
      (if (string/has-prefix? "-" prefix)
        (filter-prefix dax-flags prefix)
        (filter-prefix (array/concat @[] dax-subcommands dax-flags) prefix))

      (= cword 2)
      (case (get words 1)
        "theme"   (filter-prefix ["list"] prefix)
        "addons"  (filter-prefix ["list"] prefix)
        "plugins" (filter-prefix ["list"] prefix)
        "market"  (filter-prefix ["refresh"] prefix)
        "browse"  (filter-prefix ["refresh"] prefix)
        "tap"     (filter-prefix ["list" "add" "remove" "refresh"] prefix)
        "install" (if (string/has-prefix? "-" prefix)
                    (filter-prefix ["--ref" "-y"] prefix)
                    nil)
        nil)

      (and (= (get words 1) "install") (string/has-prefix? "-" prefix))
      (filter-prefix ["--ref" "-y"] prefix)

      nil)))
