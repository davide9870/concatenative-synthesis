{
 "patcher": {
  "fileversion": 1,
  "appversion": {
   "major": 8,
   "minor": 6,
   "revision": 5,
   "architecture": "x64",
   "modernui": 1
  },
  "classnamespace": "box",
  "rect": [
   100,
   100,
   1000,
   420
  ],
  "bglocked": 0,
  "openinpresentation": 0,
  "default_fontsize": 12.0,
  "default_fontname": "Arial",
  "boxes": [
   {
    "box": {
     "id": "obj-1",
     "maxclass": "inlet",
     "numinlets": 0,
     "numoutlets": 1,
     "outlettype": [
      ""
     ],
     "patching_rect": [
      20,
      20,
      30,
      30
     ],
     "index": 1,
     "comment": "comandi"
    }
   },
   {
    "box": {
     "id": "obj-2",
     "maxclass": "outlet",
     "numinlets": 1,
     "numoutlets": 0,
     "outlettype": [],
     "patching_rect": [
      20,
      340,
      30,
      30
     ],
     "index": 1,
     "comment": "mubu"
    }
   },
   {
    "box": {
     "id": "obj-3",
     "maxclass": "outlet",
     "numinlets": 1,
     "numoutlets": 0,
     "outlettype": [],
     "patching_rect": [
      120,
      340,
      30,
      30
     ],
     "index": 2,
     "comment": "mubu.process"
    }
   },
   {
    "box": {
     "id": "obj-4",
     "maxclass": "newobj",
     "numinlets": 1,
     "numoutlets": 7,
     "outlettype": [
      "",
      "",
      "",
      "",
      "",
      "",
      ""
     ],
     "patching_rect": [
      20,
      70,
      259,
      22
     ],
     "text": "route mubu none chop gate onset frame"
    }
   },
   {
    "box": {
     "id": "obj-5",
     "maxclass": "newobj",
     "numinlets": 1,
     "numoutlets": 1,
     "outlettype": [
      ""
     ],
     "patching_rect": [
      20,
      110,
      224,
      22
     ],
     "text": "mubu csTaratura @resamplefiles 1"
    }
   },
   {
    "box": {
     "id": "obj-6",
     "maxclass": "newobj",
     "numinlets": 2,
     "numoutlets": 4,
     "outlettype": [
      "",
      "",
      "int",
      ""
     ],
     "patching_rect": [
      60,
      150,
      1470,
      22
     ],
     "text": "mubu.process csTaratura audio descr:chop @name descr @process 0 @timetagged 1 @descr.winsize 2048 @descr.hopsize 1024 @descr.minfreq 0 @descr.moments 2 @chop.size 0. @chop.mean 1 @chop.stddev 0 @chop.duration 1"
    }
   },
   {
    "box": {
     "id": "obj-7",
     "maxclass": "newobj",
     "numinlets": 2,
     "numoutlets": 4,
     "outlettype": [
      "",
      "",
      "int",
      ""
     ],
     "patching_rect": [
      60,
      190,
      1477,
      22
     ],
     "text": "mubu.process csTaratura audio descr:chop @name descr @process 0 @timetagged 1 @descr.winsize 2048 @descr.hopsize 128 @descr.minfreq 0 @descr.moments 2 @chop.size 250. @chop.mean 1 @chop.stddev 0 @chop.duration 1"
    }
   },
   {
    "box": {
     "id": "obj-8",
     "maxclass": "newobj",
     "numinlets": 2,
     "numoutlets": 4,
     "outlettype": [
      "",
      "",
      "int",
      ""
     ],
     "patching_rect": [
      60,
      230,
      2408,
      22
     ],
     "text": "mubu.process csTaratura audio descr:gate @name descr @process 0 @timetagged 1 @descr.winsize 2048 @descr.hopsize 128 @descr.minfreq 0 @descr.moments 2 @descr.unit samples @gate.colindex 4 @gate.numcols 1 @gate.threshold -20. @gate.offthresh -40. @gate.durthresh 0. @gate.mininter 50. @gate.maxdur 0. @gate.mean 1 @gate.stddev 0 @gate.duration 1"
    }
   },
   {
    "box": {
     "id": "obj-9",
     "maxclass": "newobj",
     "numinlets": 2,
     "numoutlets": 4,
     "outlettype": [
      "",
      "",
      "int",
      ""
     ],
     "patching_rect": [
      60,
      270,
      2730,
      22
     ],
     "text": "mubu.process csTaratura audio descr:onseg @name descr @process 0 @timetagged 1 @descr.winsize 2048 @descr.hopsize 128 @descr.minfreq 0 @descr.moments 2 @prepad 0 @onseg.colindex 4 @onseg.numcols 1 @onseg.threshold 5. @onseg.offthresh -70. @onseg.filtersize 5 @onseg.mininter 50. @onseg.durthresh 0. @onseg.maxsize 10000. @onseg.startisonset 1 @onseg.mean 1 @onseg.stddev 0 @onseg.duration 1"
    }
   },
   {
    "box": {
     "id": "obj-10",
     "maxclass": "newobj",
     "numinlets": 2,
     "numoutlets": 4,
     "outlettype": [
      "",
      "",
      "int",
      ""
     ],
     "patching_rect": [
      60,
      310,
      1022,
      22
     ],
     "text": "mubu.process csTaratura audio descr @name frames @process 0 @timetagged 1 @descr.winsize 2048 @descr.hopsize 128 @descr.minfreq 0 @descr.moments 2"
    }
   }
  ],
  "lines": [
   {
    "patchline": {
     "source": [
      "obj-1",
      0
     ],
     "destination": [
      "obj-4",
      0
     ]
    }
   },
   {
    "patchline": {
     "source": [
      "obj-4",
      0
     ],
     "destination": [
      "obj-5",
      0
     ]
    }
   },
   {
    "patchline": {
     "source": [
      "obj-5",
      0
     ],
     "destination": [
      "obj-2",
      0
     ]
    }
   },
   {
    "patchline": {
     "source": [
      "obj-4",
      1
     ],
     "destination": [
      "obj-6",
      0
     ]
    }
   },
   {
    "patchline": {
     "source": [
      "obj-6",
      3
     ],
     "destination": [
      "obj-3",
      0
     ]
    }
   },
   {
    "patchline": {
     "source": [
      "obj-4",
      2
     ],
     "destination": [
      "obj-7",
      0
     ]
    }
   },
   {
    "patchline": {
     "source": [
      "obj-7",
      3
     ],
     "destination": [
      "obj-3",
      0
     ]
    }
   },
   {
    "patchline": {
     "source": [
      "obj-4",
      3
     ],
     "destination": [
      "obj-8",
      0
     ]
    }
   },
   {
    "patchline": {
     "source": [
      "obj-8",
      3
     ],
     "destination": [
      "obj-3",
      0
     ]
    }
   },
   {
    "patchline": {
     "source": [
      "obj-4",
      4
     ],
     "destination": [
      "obj-9",
      0
     ]
    }
   },
   {
    "patchline": {
     "source": [
      "obj-9",
      3
     ],
     "destination": [
      "obj-3",
      0
     ]
    }
   },
   {
    "patchline": {
     "source": [
      "obj-4",
      5
     ],
     "destination": [
      "obj-10",
      0
     ]
    }
   },
   {
    "patchline": {
     "source": [
      "obj-10",
      3
     ],
     "destination": [
      "obj-3",
      0
     ]
    }
   }
  ]
 }
}
