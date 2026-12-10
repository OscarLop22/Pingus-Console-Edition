;; -*- scheme -*-
;;
;; Nintendo 3DS controls.
;;
;; Buttons: a b x y l r start select, "touch" (the touch screen), zl zr
;; (New 3DS, or an Old 3DS with a Circle Pad Pro), and these combinations
;; worked out by the n3ds: driver:
;;   up down left right   the D-pad with neither L nor R held
;;   r+up r+down r+left r+right   R + D-pad
;;   l-tap r-tap          L or R pressed and released on their own
;;
;; Handled by the driver itself, not configurable here:
;;   L + R                in a level: the cursor changes screens (top: the
;;                        whole screen, HUD included; touch screen: only
;;                        the game world, zoomed). Touching the touch screen
;;                        also brings the cursor down there.
;;   L + D-pad, L + C-stick   in a level: move the zoomed area
;;   C-stick              the camera, like the D-pad (n3ds:scroller)
;;
;; To change the controls without rebuilding, copy this file to
;; sdmc:/3ds/pingus/controller.scm and edit it there.

(pingus-controller
 (controls
  ;; cursor: touch screen, Circle Pad
  (standard-pointer
   (n3ds:pointer (speed 1200)))

  ;; camera: C-stick, D-pad
  (standard-scroller
   (n3ds:scroller (speed 800))
   (core:button-scroller
    (up    (n3ds:button (button "up")))
    (down  (n3ds:button (button "down")))
    (left  (n3ds:button (button "left")))
    (right (n3ds:button (button "right")))))

  ;; click
  (primary-button
   (n3ds:button (button "touch"))
   (n3ds:button (button "a")))

  ;; right click
  (secondary-button
   (n3ds:button (button "b")))

  ;; previous ability (page up in the menus)
  (action-up-button
   (n3ds:button (button "r+up"))
   (n3ds:button (button "r+left"))
   (n3ds:button (button "zl"))
   (n3ds:button (button "l-tap")))

  ;; next ability (page down in the menus)
  (action-down-button
   (n3ds:button (button "r+down"))
   (n3ds:button (button "r+right"))
   (n3ds:button (button "zr"))
   (n3ds:button (button "r-tap")))

  ;; pause
  (pause-button
   (n3ds:button (button "start")))

  ;; fast forward while held
  (fast-forward-button
   (n3ds:button (button "x")))

  ;; blow up all pingus
  (armageddon-button
   (n3ds:button (button "y")))

  ;; give up the level / back in the menus
  (escape-button
   (n3ds:button (button "select")))
  ))

;; EOF ;;
