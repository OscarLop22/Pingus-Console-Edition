;; -*- scheme -*-
;;
;; Wii U controls: GamePad, Pro Controller, Classic Controller and
;; Wii Remote (+ Nunchuk). Every wiiu:button counts on all controllers.
;;
;; Buttons: a b x y l r zl zr plus minus stick-l stick-r up down left right,
;;          and "touch" (the GamePad touch screen).
;; On a Wii Remote: 1 = x, 2 = y, Nunchuk Z = zr, C = zl, and the Nunchuk
;; stick works as the right stick.
;;
;; To change the controls without rebuilding, copy this file to
;; sd:/wiiu/apps/pingus/controller.scm and edit it there.

(pingus-controller
 (controls
  ;; USB keyboard (level editor, typing names)
  (standard-keyboard
   (sdl:keyboard))

  ;; cursor: touch screen, Wii Remote pointer, left stick
  (standard-pointer
   (wiiu:pointer (speed 1000)))

  ;; camera: right stick (Nunchuk stick), D-pad
  (standard-scroller
   (wiiu:scroller (speed 1000))
   (core:button-scroller
    (up    (wiiu:button (button "up")))
    (down  (wiiu:button (button "down")))
    (left  (wiiu:button (button "left")))
    (right (wiiu:button (button "right")))))

  ;; click
  (primary-button
   (wiiu:button (button "touch"))
   (wiiu:button (button "a"))
   (wiiu:button (button "zr"))
   (wiiu:button (button "stick-l")))

  ;; right click
  (secondary-button
   (wiiu:button (button "b")))

  ;; previous / next ability
  (action-up-button
   (wiiu:button (button "l")))

  (action-down-button
   (wiiu:button (button "r")))

  ;; pause
  (pause-button
   (wiiu:button (button "plus")))

  ;; fast forward while held
  (fast-forward-button
   (wiiu:button (button "x")))

  ;; blow up all pingus
  (armageddon-button
   (wiiu:button (button "y")))

  ;; give up the level / back in the menus
  (escape-button
   (wiiu:button (button "minus")))
  ))

;; EOF ;;
