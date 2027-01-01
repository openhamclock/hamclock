//
//  LicensesPage.swift
//  HamClock
//
//  The settings panel's Licenses page: notices of HamClock and the code it includes.
//

import SwiftUI

struct LicensesPage: View {
    let back: () -> Void

    /// by paragraph: one Text this long may not draw
    private static let paragraphs: [String] = [("Licenses", "txt"), ("LICENSE", "")].flatMap { name, ext -> [String] in
        guard let url = Bundle.main.url(forResource: name, withExtension: ext),
              let text = try? String(contentsOf: url, encoding: .utf8) else { return [] }
        return text.components(separatedBy: "\n\n")
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            Text("Licenses").font(.title2.bold())
            Button("‹ Back", action: back).buttonStyle(PanelButton())
            LazyVStack(alignment: .leading, spacing: 8) {
                ForEach(Self.paragraphs.indices, id: \.self) { i in
                    Text(Self.paragraphs[i]).font(.caption).foregroundColor(.hcMuted)
                }
            }
        }
    }
}
